//! Renders the studio off screen and saves the pictures used by the documentation.
//!
//! Usage: `cargo run --example screenshots -- OUTPUT_DIRECTORY [NAME...]`

use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, Instant};

use cyberfluids_studio::checks;
use cyberfluids_studio::scenario::Scenario;
use cyberfluids_studio::ui::{Page, Studio};
use gpui_kit::assets::AllAssets;
use gpui_kit::component::{Theme, ThemeMode};
use gpui_kit::test::TestWindowExt as _;
use gpui_kit::{AppContext as _, Entity, HeadlessAppContext, WindowHandle, base::Root, px, size};

/// Scenario, iterations to run, file name.
const SCENES: [(Scenario, u32, &str); 9] = [
    (Scenario::Cavity2D, 8_000, "cavity-2d"),
    (Scenario::Cavity3D, 1_000, "cavity-3d"),
    (Scenario::Poiseuille, 6_000, "channel"),
    (Scenario::WindTunnel, 600, "wind-tunnel"),
    (Scenario::RayleighBenard, 10_000, "convection"),
    (Scenario::ShanChen, 1_500, "phase-separation"),
    (Scenario::Droplet, 3_000, "droplet"),
    (Scenario::Mixture, 2_000, "mixture"),
    (Scenario::Porous, 3_000, "porous"),
];

fn main() {
    let mut args = std::env::args().skip(1);
    let directory = PathBuf::from(args.next().expect("an output directory"));
    let names: Vec<String> = args.collect();
    let wanted = |name: &str| names.is_empty() || names.iter().any(|n| n == name);
    std::fs::create_dir_all(&directory).expect("the output directory can be created");
    let mut stage = Stage::new();
    for (scenario, steps, name) in SCENES.into_iter().filter(|scene| wanted(scene.2)) {
        stage.simulate(scenario, steps);
        stage.capture(&directory, name);
    }
    if wanted("light") {
        stage.simulate(Scenario::Poiseuille, 3_000);
        stage.set_theme(ThemeMode::Light);
        stage.capture(&directory, "light");
        stage.set_theme(ThemeMode::Dark);
    }
    if wanted("validation") {
        stage.validate();
        stage.capture(&directory, "validation");
    }
}

struct Stage {
    cx: HeadlessAppContext,
    window: WindowHandle<Root>,
    studio: Entity<Studio>,
}

impl Stage {
    fn new() -> Self {
        let mut cx = HeadlessAppContext::with_platform(
            gpui_kit::platform::current_platform(true).text_system(),
            Arc::new(AllAssets),
            gpui_kit::platform::current_headless_renderer,
        );
        cx.allow_parking();
        cx.update(gpui_kit::init);
        let mut studio = None;
        let window = cx
            .open_window(size(px(1360.), px(860.)), |window, cx| {
                let view = cx.new(|cx| Studio::new(window, cx));
                studio = Some(view.clone());
                cx.new(|cx| Root::new(view, window, cx))
            })
            .expect("a headless window");
        let mut stage = Self { cx, window, studio: studio.expect("the window was built") };
        stage.set_theme(ThemeMode::Dark);
        stage
    }

    fn set_theme(&mut self, mode: ThemeMode) {
        self.cx.update(|cx| Theme::change(mode, None, cx));
    }

    fn simulate(&mut self, scenario: Scenario, steps: u32) {
        let simulator = self.cx.update(|cx| self.studio.read(cx).simulator.clone());
        self.cx.update(|cx| simulator.update(cx, |s, cx| s.select_scenario(scenario, cx)));
        // Several batches, so that the history chart has something to show.
        for batch in 1..=20u64 {
            let target = batch * u64::from(steps / 20);
            self.cx.update(|cx| simulator.update(cx, |s, cx| s.step(steps / 20, cx)));
            let deadline = Instant::now() + Duration::from_secs(120);
            loop {
                let done = self.cx.update_window(self.window.into(), |_, window, cx| {
                    simulator.update(cx, |s, cx| {
                        s.poll(window, cx);
                        s.frame().is_some_and(|f| f.steps == target)
                    })
                });
                if done.expect("the window is open") {
                    break;
                }
                assert!(Instant::now() < deadline, "{scenario:?} takes too long");
                std::thread::sleep(Duration::from_millis(2));
            }
        }
    }

    /// Show the validation page with the results of the quick checks.
    fn validate(&mut self) {
        let quick = ["Channel flow", "Porous medium", "Checkpoint", "STL import", "CUDA backend"];
        let queue: Vec<_> = checks::ALL
            .iter()
            .enumerate()
            .filter(|(_, check)| quick.contains(&check.name))
            .map(|(i, _)| i)
            .collect();
        let validation = self.cx.update(|cx| self.studio.read(cx).validation.clone());
        self.cx.update(|cx| {
            self.studio.update(cx, |studio, _| studio.page = Page::Validate);
            validation.update(cx, |v, cx| v.run(queue, cx));
        });
    }

    fn capture(&mut self, directory: &Path, name: &str) {
        // Draw what changed, then let transitions finish and draw once more.
        for _ in 0..2 {
            self.cx.run_until_parked();
            self.cx
                .update_window(self.window.into(), |_, window, cx| window.render_frame(cx))
                .expect("the window is open");
            self.cx.advance_clock(Duration::from_secs(1));
            std::thread::sleep(Duration::from_millis(500));
        }
        let image = self.cx.capture_screenshot(self.window.into()).expect("a GPU to render with");
        let path = directory.join(format!("{name}.png"));
        image.save(&path).expect("the picture can be written");
        println!("{}", path.display());
    }
}
