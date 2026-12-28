//! Runs a simulation on its own thread.
//!
//! The thread owns the [`Simulation`]. The interface sends [`Command`]s and picks up
//! the most recent [`Frame`] whenever it is ready to draw; frames it is too slow to
//! collect are replaced, not queued.

use std::path::PathBuf;
use std::sync::mpsc::{Receiver, Sender, TryRecvError, channel};
use std::sync::{Arc, Mutex, PoisonError};
use std::thread::JoinHandle;
use std::time::{Duration, Instant};

use cyberfluids::{Axis, Profile, Result, Setup, Simulation, Slice};

use crate::field::{self, VORTICITY};

/// Which plane of which field to show.
#[derive(Debug, Clone, PartialEq)]
pub struct View {
    /// Field name. An unknown name shows the scenario's first field.
    pub field: String,
    /// Slice normal; ignored for 2D simulations.
    pub axis: Axis,
    /// Slice position as a fraction of the extent.
    pub position: f64,
}

/// A request to the worker.
#[derive(Debug)]
pub enum Command {
    /// Replace the simulation. Frames from then on carry `generation`.
    Load {
        setup: Setup,
        generation: u64,
    },
    /// Run continuously, or pause.
    Run(bool),
    /// Pause, then advance by this many iterations.
    Step(u32),
    /// Change what frames show.
    Show(View),
    ExportVtk(PathBuf),
    SaveCheckpoint(PathBuf),
    LoadCheckpoint(PathBuf),
}

/// Something to tell the user.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Notice {
    Done(String),
    Failed(String),
}

/// A snapshot of the simulation.
#[derive(Debug, Clone)]
pub struct Frame {
    /// Identifies the [`Command::Load`] this frame belongs to.
    pub generation: u64,
    pub running: bool,
    pub steps: u64,
    pub dims: [usize; 3],
    /// Fields that can be shown, including derived ones.
    pub fields: Vec<String>,
    pub field: String,
    pub slice: Slice,
    /// Slice normal and index actually shown.
    pub axis: Axis,
    pub index: usize,
    /// In-plane velocity, if the simulation has one.
    pub velocity: Option<(Slice, Slice)>,
    pub diagnostics: Vec<(String, f64)>,
    pub profile: Profile,
    pub supports_checkpoints: bool,
    /// Million lattice updates per second over the last batch of work.
    pub mlups: f64,
}

/// What the worker last had to say.
#[derive(Debug, Default)]
struct Mailbox {
    frame: Option<Box<Frame>>,
    notices: Vec<Notice>,
}

/// Handle to the worker thread, which stops when this is dropped.
pub struct Worker {
    commands: Option<Sender<Command>>,
    mailbox: Arc<Mutex<Mailbox>>,
    thread: Option<JoinHandle<()>>,
}

impl Worker {
    pub fn spawn() -> Self {
        let (commands, receiver) = channel();
        let mailbox = Arc::new(Mutex::new(Mailbox::default()));
        let thread = std::thread::Builder::new()
            .name("simulation".into())
            .spawn({
                let mailbox = mailbox.clone();
                move || Engine::new(mailbox).serve(&receiver)
            })
            .expect("the system can start a thread");
        Self { commands: Some(commands), mailbox, thread: Some(thread) }
    }

    pub fn send(&self, command: Command) {
        if let Some(commands) = &self.commands {
            // Fails only if the worker panicked; its last frame then stays on screen.
            let _ = commands.send(command);
        }
    }

    /// Take the newest frame and any notices since the last call.
    pub fn poll(&self) -> (Option<Box<Frame>>, Vec<Notice>) {
        let mut mailbox = self.mailbox.lock().unwrap_or_else(PoisonError::into_inner);
        (mailbox.frame.take(), std::mem::take(&mut mailbox.notices))
    }
}

impl Drop for Worker {
    fn drop(&mut self) {
        self.commands = None; // disconnects the channel, which ends the thread
        if let Some(thread) = self.thread.take() {
            let _ = thread.join();
        }
    }
}

/// Target time between frames while running.
const FRAME_TIME: Duration = Duration::from_millis(33);

/// State on the worker thread.
struct Engine {
    sim: Option<Simulation>,
    generation: u64,
    running: bool,
    view: View,
    mlups: f64,
    /// Iterations per batch, adapted to fill the frame time.
    batch: u32,
    /// How long producing the last frame took.
    readout: Duration,
    mailbox: Arc<Mutex<Mailbox>>,
}

impl Engine {
    fn new(mailbox: Arc<Mutex<Mailbox>>) -> Self {
        Self {
            sim: None,
            generation: 0,
            running: false,
            view: View { field: String::new(), axis: Axis::Z, position: 0.5 },
            mlups: 0.0,
            batch: 1,
            readout: Duration::ZERO,
            mailbox,
        }
    }

    fn serve(mut self, commands: &Receiver<Command>) {
        loop {
            // Block while idle; while running, only drain what has already arrived.
            let command = if self.running {
                match commands.try_recv() {
                    Ok(command) => Some(command),
                    Err(TryRecvError::Empty) => None,
                    Err(TryRecvError::Disconnected) => return,
                }
            } else {
                match commands.recv() {
                    Ok(command) => Some(command),
                    Err(_) => return,
                }
            };
            let outcome = match command {
                Some(command) => self.handle(command),
                None => self.run_batch(),
            };
            if let Err(error) = outcome {
                self.running = false;
                self.notify(Notice::Failed(error.to_string()));
                self.publish_or_report();
            }
        }
    }

    fn handle(&mut self, command: Command) -> Result<()> {
        match command {
            Command::Load { setup, generation } => {
                self.running = false;
                self.sim = None; // release the old grid before allocating the new one
                self.generation = generation;
                self.batch = 1;
                self.mlups = 0.0;
                self.sim = Some(Simulation::new(&setup)?);
                self.publish()
            }
            Command::Run(running) => {
                self.running = running && self.sim.is_some();
                self.publish()
            }
            Command::Step(steps) => {
                self.running = false;
                self.advance(steps)?;
                self.publish()
            }
            Command::Show(view) => {
                self.view = view;
                self.publish()
            }
            Command::ExportVtk(path) => {
                self.file_action("Exported", path, |sim, path| sim.write_vtk(path))
            }
            Command::SaveCheckpoint(path) => {
                self.file_action("Saved", path, |sim, path| sim.save_checkpoint(path))
            }
            Command::LoadCheckpoint(path) => {
                self.file_action("Restored", path, |sim, path| sim.load_checkpoint(path))?;
                self.publish()
            }
        }
    }

    /// Run `action` on the simulation. Failure is reported without stopping it.
    fn file_action(
        &mut self,
        verb: &str,
        path: PathBuf,
        action: impl FnOnce(&mut Simulation, &PathBuf) -> Result<()>,
    ) -> Result<()> {
        let Some(sim) = &mut self.sim else { return Ok(()) };
        let notice = match action(sim, &path) {
            Ok(()) => Notice::Done(format!("{verb} {}", path.display())),
            Err(error) => Notice::Failed(error.to_string()),
        };
        self.notify(notice);
        Ok(())
    }

    fn run_batch(&mut self) -> Result<()> {
        let elapsed = self.advance(self.batch)?;
        // Spend at least three quarters of the time computing, even when reading a
        // large grid is slow, and never change pace abruptly.
        let target = FRAME_TIME.max(3 * self.readout);
        let ratio = target.as_secs_f64() / elapsed.as_secs_f64().max(1e-6);
        self.batch = (f64::from(self.batch) * ratio.clamp(0.25, 4.0)).clamp(1.0, 1e5) as u32;
        self.publish()
    }

    fn advance(&mut self, steps: u32) -> Result<Duration> {
        let Some(sim) = &mut self.sim else { return Ok(Duration::ZERO) };
        let start = Instant::now();
        sim.run(steps)?;
        let elapsed = start.elapsed();
        let cells: usize = sim.dims().iter().product();
        self.mlups = cells as f64 * f64::from(steps) / elapsed.as_secs_f64().max(1e-9) / 1e6;
        Ok(elapsed)
    }

    /// Produce a frame, stopping the run if the solution has blown up.
    fn publish(&mut self) -> Result<()> {
        let start = Instant::now();
        let Some(mut frame) = self.frame()? else { return Ok(()) };
        self.readout = start.elapsed();
        let diverged = frame.slice.values.iter().any(|v| !v.is_finite())
            || frame.diagnostics.iter().any(|(_, v)| !v.is_finite());
        if diverged && self.running {
            self.running = false;
            self.notify(Notice::Failed(format!(
                "The simulation diverged by step {}. Lower the speed or the Reynolds number, \
                 or use a finer grid.",
                frame.steps
            )));
        }
        frame.running = self.running;
        self.lock().frame = Some(frame);
        Ok(())
    }

    fn publish_or_report(&mut self) {
        if let Err(error) = self.publish() {
            self.notify(Notice::Failed(error.to_string()));
        }
    }

    fn frame(&mut self) -> Result<Option<Box<Frame>>> {
        let Some(sim) = &mut self.sim else { return Ok(None) };
        let axis = if sim.is_3d() { self.view.axis } else { Axis::Z };
        let extent = sim.dims()[axis as usize];
        let index = (self.view.position.clamp(0.0, 1.0) * (extent - 1) as f64).round() as usize;

        let velocity = in_plane_velocity(sim, axis, index)?;
        let mut fields = sim.fields().to_vec();
        if velocity.is_some() {
            fields.push(VORTICITY.into());
        }
        let field = if fields.contains(&self.view.field) {
            self.view.field.clone()
        } else {
            fields[0].clone()
        };
        let slice = match &velocity {
            Some((ua, ub)) if field == VORTICITY => field::vorticity(ua, ub),
            _ => sim.slice(&field, axis, index)?,
        };
        Ok(Some(Box::new(Frame {
            generation: self.generation,
            running: self.running,
            steps: sim.steps(),
            dims: sim.dims(),
            fields,
            field,
            slice,
            axis,
            index,
            velocity,
            diagnostics: sim.diagnostics(),
            profile: sim.profile()?,
            supports_checkpoints: sim.supports_checkpoints(),
            mlups: self.mlups,
        })))
    }

    fn notify(&self, notice: Notice) {
        self.lock().notices.push(notice);
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, Mailbox> {
        self.mailbox.lock().unwrap_or_else(PoisonError::into_inner)
    }
}

/// The two in-plane axes of a slice, in the order the engine stores them.
pub fn plane_axes(normal: Axis) -> [&'static str; 2] {
    match normal {
        Axis::X => ["y", "z"],
        Axis::Y => ["x", "z"],
        Axis::Z => ["x", "y"],
    }
}

fn in_plane_velocity(
    sim: &mut Simulation,
    axis: Axis,
    index: usize,
) -> Result<Option<(Slice, Slice)>> {
    let [a, b] = plane_axes(axis).map(|axis| format!("u{axis}"));
    if !sim.fields().contains(&a) {
        return Ok(None);
    }
    Ok(Some((sim.slice(&a, axis, index)?, sim.slice(&b, axis, index)?)))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::scenario::{Options, Scenario};

    /// Poll until a frame satisfies `accept`, collecting notices on the way.
    fn wait(worker: &Worker, accept: impl Fn(&Frame) -> bool) -> (Box<Frame>, Vec<Notice>) {
        let deadline = Instant::now() + Duration::from_secs(20);
        let mut notices = Vec::new();
        while Instant::now() < deadline {
            let (frame, new) = worker.poll();
            notices.extend(new);
            if let Some(frame) = frame.filter(|f| accept(f)) {
                return (frame, notices);
            }
            std::thread::sleep(Duration::from_millis(2));
        }
        panic!("no matching frame; notices: {notices:?}");
    }

    fn load(worker: &Worker, scenario: Scenario, generation: u64) {
        let setup = scenario.setup(&scenario.defaults(), &Options::default());
        worker.send(Command::Load { setup, generation });
    }

    #[test]
    fn runs_pauses_and_steps() {
        let worker = Worker::spawn();
        load(&worker, Scenario::Poiseuille, 1);
        worker.send(Command::Run(true));
        wait(&worker, |f| f.running && f.steps > 10);
        worker.send(Command::Run(false));
        let paused = wait(&worker, |f| !f.running).0;
        worker.send(Command::Step(7));
        let stepped = wait(&worker, |f| f.steps != paused.steps).0;
        assert_eq!(stepped.steps, paused.steps + 7);
        assert!(!stepped.running);
    }

    #[test]
    fn shows_the_requested_plane_and_derived_fields() {
        let worker = Worker::spawn();
        load(&worker, Scenario::Cavity3D, 3);
        worker.send(Command::Step(20));
        worker.send(Command::Show(View { field: VORTICITY.into(), axis: Axis::Y, position: 1.0 }));
        let frame = wait(&worker, |f| f.field == VORTICITY).0;
        assert_eq!((frame.generation, frame.axis, frame.index), (3, Axis::Y, 31));
        assert!(frame.velocity.is_some());
    }

    #[test]
    fn unknown_field_falls_back_to_the_first() {
        let worker = Worker::spawn();
        worker.send(Command::Show(View { field: "ux".into(), axis: Axis::Z, position: 0.5 }));
        load(&worker, Scenario::ShanChen, 1);
        assert_eq!(wait(&worker, |_| true).0.field, "density");
    }

    #[test]
    fn divergence_stops_the_run() {
        let worker = Worker::spawn();
        let setup = Setup::Cavity2D {
            nx: 32,
            ny: 32,
            omega: 1.999,
            lid_velocity: 0.9,
            collision: cyberfluids::Collision::Bgk,
        };
        worker.send(Command::Load { setup, generation: 1 });
        worker.send(Command::Run(true));
        let (frame, mut notices) = wait(&worker, |f| f.steps > 0 && !f.running);
        notices.extend(worker.poll().1);
        assert!(!frame.running);
        assert!(
            matches!(&notices[..], [Notice::Failed(m)] if m.contains("diverged")),
            "{notices:?}"
        );
    }

    #[test]
    fn a_rejected_setup_is_reported_and_the_worker_survives() {
        let worker = Worker::spawn();
        let setup = Setup::Poiseuille { nx: 8, ny: 8, omega: 3.0, force: 0.0 };
        worker.send(Command::Load { setup, generation: 1 });
        load(&worker, Scenario::Poiseuille, 2);
        let (frame, notices) = wait(&worker, |f| f.generation == 2);
        assert_eq!(frame.steps, 0);
        assert!(matches!(&notices[..], [Notice::Failed(m)] if m.contains("omega")));
    }

    #[test]
    fn checkpoint_failure_does_not_stop_a_run() {
        let worker = Worker::spawn();
        load(&worker, Scenario::RayleighBenard, 1);
        worker.send(Command::Run(true));
        worker.send(Command::SaveCheckpoint("unused.npy".into()));
        let mark = wait(&worker, |f| f.running && f.steps > 0).0.steps;
        let (_, notices) = wait(&worker, |f| f.running && f.steps > mark + 50);
        let _ = notices; // may have arrived with the earlier frame
    }
}
