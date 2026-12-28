//! Drives the studio's interface with simulated clicks against the real engine.

use std::time::{Duration, Instant};

use cyberfluids::{Axis, Backend};
use cyberfluids_studio::checks::{self, Outcome};
use cyberfluids_studio::ui::Studio;
use cyberfluids_studio::worker::{Frame, View};
use gpui_kit::base::Root;
use gpui_kit::test::TestWindowExt as _;
use gpui_kit::{AppContext as _, Entity, TestAppContext, WindowHandle, px, size};

struct Harness<'a> {
    window: WindowHandle<Root>,
    studio: Entity<Studio>,
    cx: &'a mut TestAppContext,
}

impl<'a> Harness<'a> {
    fn open(cx: &'a mut TestAppContext) -> Self {
        // The worker is a real thread, which the test scheduler cannot see.
        cx.executor().allow_parking();
        cx.update(gpui_kit::init);
        let mut studio = None;
        let window = cx.open_window(size(px(1360.), px(1400.)), |window, cx| {
            let view = cx.new(|cx| Studio::new(window, cx));
            studio = Some(view.clone());
            Root::new(view, window, cx)
        });
        let mut harness = Self { window, studio: studio.unwrap(), cx };
        harness.wait(|_| true);
        harness
    }

    fn click(&mut self, id: &'static str) {
        self.cx
            .update_window(self.window.into(), |_, window, cx| {
                window.render_frame(cx);
                window.click(id, cx);
            })
            .unwrap();
        self.cx.run_until_parked();
    }

    /// The text of a readout.
    fn text(&mut self, id: &'static str) -> String {
        self.cx
            .update_window(self.window.into(), |_, window, cx| {
                window.render_frame(cx);
                window.find(id).label().expect("a readout").to_string()
            })
            .unwrap()
    }

    fn poll(&mut self) -> Option<Frame> {
        let studio = self.studio.clone();
        self.cx
            .update_window(self.window.into(), |_, window, cx| {
                let simulator = studio.read(cx).simulator.clone();
                simulator.update(cx, |simulator, cx| {
                    simulator.poll(window, cx);
                    simulator.frame().cloned()
                })
            })
            .unwrap()
    }

    /// Wait until the displayed frame satisfies `accept`.
    fn wait(&mut self, accept: impl Fn(&Frame) -> bool) -> Frame {
        let deadline = Instant::now() + Duration::from_secs(30);
        while Instant::now() < deadline {
            if let Some(frame) = self.poll().filter(|f| accept(f)) {
                self.cx.run_until_parked();
                return frame;
            }
            std::thread::sleep(Duration::from_millis(2));
        }
        panic!("the expected frame did not arrive");
    }
}

#[gpui_kit::test]
fn run_pause_step_and_reset(cx: &mut TestAppContext) {
    let mut ui = Harness::open(cx);
    ui.click("run");
    ui.wait(|f| f.running && f.steps > 0);
    ui.click("run");
    let paused = ui.wait(|f| !f.running).steps;
    ui.click("step-100");
    ui.wait(|f| f.steps == paused + 100);
    assert_eq!(ui.text("steps"), (paused + 100).to_string());
    ui.click("reset");
    ui.wait(|f| f.steps == 0);
}

#[gpui_kit::test]
fn every_scenario_can_be_selected_and_advanced(cx: &mut TestAppContext) {
    let mut ui = Harness::open(cx);
    for (button, field) in [
        ("scenario-Cavity3D", "speed"),
        ("scenario-Poiseuille", "speed"),
        ("scenario-WindTunnel", "speed"),
        ("scenario-RayleighBenard", "temperature"),
        ("scenario-ShanChen", "density"),
        ("scenario-Droplet", "density"),
        ("scenario-Mixture", "phase (A - B)"),
        ("scenario-Porous", "speed"),
        ("scenario-Cavity2D", "speed"),
    ] {
        let before = ui.poll().unwrap().generation;
        ui.click(button);
        ui.wait(|f| f.generation == before + 1);
        ui.click("step-1");
        let frame = ui.wait(|f| f.steps == 1);
        assert_eq!(frame.field, field, "{button}");
        assert!(frame.slice.values.iter().all(|v| v.is_finite()), "{button}");
    }
}

#[gpui_kit::test]
fn changing_an_option_restarts_a_running_simulation(cx: &mut TestAppContext) {
    let mut ui = Harness::open(cx);
    ui.click("run");
    let first = ui.wait(|f| f.running && f.steps > 0).generation;
    ui.click("Collision model-2");
    ui.wait(|f| f.generation == first + 1 && f.running && f.steps > 0);
    // Picking the same option again is not a change.
    ui.click("Collision model-2");
    assert_eq!(ui.wait(|f| f.steps > 0).generation, first + 1);
}

#[gpui_kit::test]
fn slices_and_derived_fields_of_a_3d_run(cx: &mut TestAppContext) {
    let mut ui = Harness::open(cx);
    ui.click("scenario-Cavity3D");
    ui.wait(|f| f.dims == [32, 32, 32]);
    assert_eq!(ui.text("slice"), "y = 16");
    ui.click("Slice across-0");
    ui.wait(|f| f.axis == Axis::X);
    let simulator = ui.cx.read(|cx| ui.studio.read(cx).simulator.clone());
    let view = View { field: "vorticity".into(), axis: Axis::Z, position: 1.0 };
    simulator.update(ui.cx, |s, cx| s.show(view, cx));
    assert_eq!(ui.wait(|f| f.field == "vorticity").index, 31);
    assert_eq!(ui.text("slice"), "z = 31");
}

#[gpui_kit::test]
fn hovering_the_field_reads_its_value(cx: &mut TestAppContext) {
    let mut ui = Harness::open(cx);
    ui.click("step-100");
    let frame = ui.wait(|f| f.steps == 100);
    assert!(ui.text("probe").starts_with("Point at"));
    ui.cx
        .update_window(ui.window.into(), |_, window, cx| {
            window.render_frame(cx);
            window.hover("field-view", cx);
        })
        .unwrap();
    let expected = checks::number(frame.slice.at(64, 63));
    let probe = ui.text("probe");
    let alternative = checks::number(frame.slice.at(64, 64));
    assert!(probe.starts_with("x = 64, y = 6"), "{probe}");
    assert!(probe.ends_with(&expected) || probe.ends_with(&alternative), "{probe}");
}

#[gpui_kit::test]
fn unavailable_backends_cannot_be_picked(cx: &mut TestAppContext) {
    let mut ui = Harness::open(cx);
    ui.click("scenario-WindTunnel");
    let before = ui.wait(|f| f.dims[2] > 1).generation;
    for (button, backend) in [("Run on-1", Backend::Cuda), ("Run on-2", Backend::OpenCl)] {
        if !backend.is_available() {
            ui.click(button);
        }
    }
    ui.click("step-1");
    assert_eq!(ui.wait(|f| f.steps == 1).generation, before);
}

#[gpui_kit::test]
fn a_check_runs_from_the_validation_page(cx: &mut TestAppContext) {
    let ui = Harness::open(cx);
    let porous = checks::ALL.iter().position(|c| c.name == "Porous medium").unwrap();
    let validation = ui.cx.read(|cx| ui.studio.read(cx).validation.clone());
    validation.update(ui.cx, |v, cx| v.run(vec![porous], cx));
    ui.cx.run_until_parked();
    ui.cx.read(|cx| {
        let validation = validation.read(cx);
        assert!(!validation.is_running());
        assert!(matches!(validation.outcome(porous), Some(Outcome::Passed(_))));
    });
}
