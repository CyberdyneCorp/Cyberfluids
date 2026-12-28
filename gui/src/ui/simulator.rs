//! State and behaviour of the Simulate page. [`controls`](super::controls) and
//! [`inspector`](super::inspector) draw its side panels.

use std::cell::Cell;
use std::path::{Path, PathBuf};
use std::rc::Rc;
use std::sync::Arc;
use std::time::Duration;

use cyberfluids::{Axis, Backend, Setup};
use gpui_kit::assets::IconName;
use gpui_kit::base::ValueMapping;
use gpui_kit::component::button::{Button, ButtonVariants as _};
use gpui_kit::component::select::{Select, SelectEvent, SelectState};
use gpui_kit::component::slider::{Slider, SliderEvent, SliderState};
use gpui_kit::component::switch::Switch;
use gpui_kit::component::{
    ActiveTheme as _, Disableable as _, Icon, IndexPath, Sizable as _, h_flex, v_flex,
};
use gpui_kit::prelude::*;
use gpui_kit::{
    Bounds, Context, Entity, MouseMoveEvent, PathPromptOptions, Pixels, Point, RenderImage,
    SharedString, Subscription, TestSupportExt as _, Window, canvas, div, px,
};

use super::chart::{LineChart, Series};
use super::viewport;
use super::{Choice, choices, muted, readout};
use crate::checks::number;
use crate::field::{self, Arrow, ColorMap};
use crate::scenario::{Options, Param, Scale, Scenario};
use crate::worker::{Command, Frame, Notice, View, Worker, plane_axes};

type NameSelect = SelectState<Vec<SharedString>>;

/// The slider of one scenario parameter.
pub(super) struct ParamSlider {
    pub param: Param,
    pub state: Entity<SliderState>,
    _subscription: Subscription,
}

/// The current frame, prepared for painting.
struct Picture {
    image: Arc<RenderImage>,
    arrows: Arc<Vec<Arrow>>,
    range: (f64, f64),
    map: ColorMap,
}

pub struct Simulator {
    pub(super) scenario: Scenario,
    pub(super) values: Vec<f64>,
    pub(super) options: Options,
    pub(super) sliders: Vec<ParamSlider>,
    /// Backends that work on this machine.
    pub(super) backends: Vec<Backend>,
    worker: Worker,
    /// Counts loads, to tell frames of the current simulation from older ones.
    generation: u64,
    pub(super) frame: Option<Box<Frame>>,
    picture: Option<Picture>,
    pub(super) notice: Option<Notice>,
    view: View,
    /// Colour map picked by the user; otherwise it follows the field.
    map: Option<ColorMap>,
    show_arrows: bool,
    field_select: Entity<NameSelect>,
    map_select: Entity<NameSelect>,
    position_slider: Entity<SliderState>,
    /// Where the field was last drawn.
    image_bounds: Rc<Cell<Bounds<Pixels>>>,
    probe: Option<[usize; 2]>,
    /// Diagnostics over time: iteration, then one value per diagnostic.
    history: Vec<(u64, Vec<f64>)>,
    /// Index of the diagnostic plotted over time.
    pub(super) tracked: usize,
    pub(super) profile_chart: Entity<LineChart>,
    pub(super) history_chart: Entity<LineChart>,
    _subscriptions: Vec<Subscription>,
}

/// Longest history kept; beyond it every other sample is dropped.
const HISTORY: usize = 1024;

impl Simulator {
    pub fn new(window: &mut Window, cx: &mut Context<Self>) -> Self {
        let field_select = cx.new(|cx| NameSelect::new(Vec::new(), None, window, cx));
        let maps = std::iter::once("Automatic").chain(ColorMap::ALL.map(ColorMap::name));
        let maps: Vec<SharedString> = maps.map(Into::into).collect();
        let map_select = cx.new(|cx| NameSelect::new(maps, Some(IndexPath::default()), window, cx));
        let position_slider =
            cx.new(|_| SliderState::new().min(0.).max(1.).step(0.001).default_value(0.5));
        let subscriptions = vec![
            cx.subscribe(&field_select, |this, _, event: &SelectEvent<Vec<SharedString>>, cx| {
                if let SelectEvent::Confirm(Some(name)) = event {
                    this.show(View { field: name.to_string(), ..this.view.clone() }, cx);
                }
            }),
            cx.subscribe(&map_select, |this, _, event: &SelectEvent<Vec<SharedString>>, cx| {
                if let SelectEvent::Confirm(Some(name)) = event {
                    this.map = ColorMap::ALL.into_iter().find(|m| m.name() == name.as_ref());
                    this.redraw(cx);
                }
            }),
            cx.subscribe(&position_slider, |this, _, event: &SliderEvent, cx| {
                if let SliderEvent::Change(value) = event {
                    let position = f64::from(value.end());
                    this.show(View { position, ..this.view.clone() }, cx);
                }
            }),
        ];
        let mut this = Self {
            scenario: Scenario::Cavity2D,
            values: Vec::new(),
            options: Options::default(),
            sliders: Vec::new(),
            backends: [Backend::Cpu, Backend::Cuda, Backend::OpenCl]
                .into_iter()
                .filter(|b| b.is_available())
                .collect(),
            worker: Worker::spawn(),
            generation: 0,
            frame: None,
            picture: None,
            notice: None,
            view: View { field: String::new(), axis: Axis::Y, position: 0.5 },
            map: None,
            show_arrows: true,
            field_select,
            map_select,
            position_slider,
            image_bounds: Rc::default(),
            probe: None,
            history: Vec::new(),
            tracked: 0,
            profile_chart: cx.new(|_| LineChart::default()),
            history_chart: cx.new(|_| LineChart::default()),
            _subscriptions: subscriptions,
        };
        this.select_scenario(Scenario::Cavity2D, cx);
        cx.spawn_in(window, async move |this, cx| {
            loop {
                cx.background_executor().timer(Duration::from_millis(16)).await;
                if this.update_in(cx, |this, window, cx| this.poll(window, cx)).is_err() {
                    return;
                }
            }
        })
        .detach();
        this
    }

    // --- Setup ---

    pub fn select_scenario(&mut self, scenario: Scenario, cx: &mut Context<Self>) {
        self.scenario = scenario;
        self.view.field = String::new(); // the scenario's main field
        // Cut 3D domains across the span, or lengthwise for the wind tunnel.
        self.view.axis = if scenario == Scenario::WindTunnel { Axis::Z } else { Axis::Y };
        self.tracked = 0;
        self.worker.send(Command::Show(self.view.clone()));
        self.reset_parameters(cx);
    }

    pub fn reset_parameters(&mut self, cx: &mut Context<Self>) {
        self.values = self.scenario.defaults();
        self.sliders = self
            .scenario
            .params()
            .iter()
            .enumerate()
            .map(|(i, param)| {
                let state = cx.new(|_| slider_state(param));
                let subscription = cx.subscribe(&state, move |this, _, event, cx| match event {
                    SliderEvent::Change(value) => {
                        this.values[i] = param.snap(f64::from(value.end()));
                        cx.notify();
                    }
                    SliderEvent::Release(_) => this.rebuild(cx),
                });
                ParamSlider { param: *param, state, _subscription: subscription }
            })
            .collect();
        self.rebuild(cx);
    }

    pub(super) fn setup(&self) -> Setup {
        self.scenario.setup(&self.values, &self.options)
    }

    /// Start over with the current parameters, and keep running if it was.
    pub fn rebuild(&mut self, cx: &mut Context<Self>) {
        let running = self.is_running();
        self.generation += 1;
        self.notice = None;
        self.history.clear();
        self.probe = None;
        self.worker.send(Command::Load { setup: self.setup(), generation: self.generation });
        if running {
            self.worker.send(Command::Run(true));
        }
        cx.notify();
    }

    pub(super) fn change_options(
        &mut self,
        change: impl FnOnce(&mut Options),
        cx: &mut Context<Self>,
    ) {
        let before = self.options.clone();
        change(&mut self.options);
        if self.options != before {
            self.rebuild(cx);
        }
    }

    // --- Running ---

    pub fn is_running(&self) -> bool {
        self.frame.as_ref().is_some_and(|f| f.running)
    }

    /// The most recent frame of the current simulation.
    pub fn frame(&self) -> Option<&Frame> {
        self.frame.as_deref()
    }

    pub fn toggle_run(&mut self, _: &mut Context<Self>) {
        self.worker.send(Command::Run(!self.is_running()));
    }

    pub fn step(&mut self, steps: u32, _: &mut Context<Self>) {
        self.worker.send(Command::Step(steps));
    }

    /// Change what is displayed.
    pub fn show(&mut self, view: View, cx: &mut Context<Self>) {
        self.view = view;
        self.worker.send(Command::Show(self.view.clone()));
        cx.notify();
    }

    /// Pick up what the worker produced since the last call.
    pub fn poll(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        let (frame, notices) = self.worker.poll();
        if let Some(notice) = notices.into_iter().next_back() {
            if matches!(notice, Notice::Failed(_)) && frame.is_none() {
                self.forget_stale_frame(cx);
            }
            self.notice = Some(notice);
            cx.notify();
        }
        if let Some(frame) = frame.filter(|f| f.generation == self.generation) {
            self.accept(frame, window, cx);
        }
    }

    /// Drop the picture of a previous simulation once the current one failed to load.
    fn forget_stale_frame(&mut self, cx: &mut Context<Self>) {
        if self.frame.as_ref().is_some_and(|f| f.generation != self.generation) {
            self.frame = None;
            self.replace_picture(None, cx);
        }
    }

    fn accept(&mut self, frame: Box<Frame>, window: &mut Window, cx: &mut Context<Self>) {
        self.record(&frame);
        if self.frame.as_ref().is_none_or(|old| old.fields != frame.fields) {
            let names: Vec<SharedString> = frame.fields.iter().map(Into::into).collect();
            self.field_select.update(cx, |select, cx| select.set_items(names, window, cx));
        }
        let selected = SharedString::from(&frame.field);
        self.field_select.update(cx, |select, cx| {
            if select.selected_value() != Some(&selected) {
                select.set_selected_value(&selected, window, cx);
            }
        });
        self.frame = Some(frame);
        self.redraw(cx);
        self.update_charts(cx);
    }

    // --- Drawing ---

    /// Rebuild the picture from the current frame.
    fn redraw(&mut self, cx: &mut Context<Self>) {
        let Some(frame) = &self.frame else { return };
        let map = self.map.unwrap_or_else(|| field::default_map(&frame.field));
        let range = field::range(&frame.slice, map);
        let arrows = match &frame.velocity {
            Some((ua, ub)) if self.show_arrows => field::arrows(ua, ub, 28),
            _ => Vec::new(),
        };
        let image = viewport::to_render_image(&field::render(&frame.slice, map, range));
        let picture = Picture { image, arrows: Arc::new(arrows), range, map };
        self.replace_picture(Some(picture), cx);
    }

    fn replace_picture(&mut self, picture: Option<Picture>, cx: &mut Context<Self>) {
        if let Some(old) = std::mem::replace(&mut self.picture, picture) {
            // Free the texture. This view's window is borrowed here, so wait for it.
            cx.defer(move |cx| cx.drop_image(old.image, None));
        }
        cx.notify();
    }

    fn record(&mut self, frame: &Frame) {
        // Restoring a checkpoint may go back in time.
        self.history.retain(|(steps, _)| *steps < frame.steps);
        self.history.push((frame.steps, frame.diagnostics.iter().map(|d| d.1).collect()));
        if self.history.len() > HISTORY {
            let mut keep = false;
            self.history.retain(|_| {
                keep = !keep;
                keep
            });
        }
    }

    pub(super) fn update_charts(&mut self, cx: &mut Context<Self>) {
        let Some(frame) = &self.frame else { return };
        let line = |name: &str, values: &[f64]| Series {
            name: name.into(),
            points: values.iter().enumerate().map(|(i, v)| [i as f64, *v]).collect(),
        };
        let mut profile = vec![line("simulated", &frame.profile.values)];
        profile.extend(frame.profile.reference.iter().map(|r| line("reference", r)));
        let tracked = self.tracked;
        let history = frame.diagnostics.get(tracked).map(|(name, _)| Series {
            name: name.clone(),
            points: self.history.iter().map(|(s, v)| [*s as f64, v[tracked]]).collect(),
        });
        self.profile_chart.update(cx, |chart, cx| chart.set("cell", profile, cx));
        self.history_chart
            .update(cx, |chart, cx| chart.set("step", history.into_iter().collect(), cx));
    }

    // --- Files ---

    /// Ask for a file to write, then hand it to `then`.
    fn save_as(
        &mut self,
        extension: &str,
        window: &mut Window,
        cx: &mut Context<Self>,
        then: impl FnOnce(&mut Self, PathBuf, &mut Context<Self>) + 'static,
    ) {
        let name = self.scenario.title().to_lowercase().replace(' ', "-");
        let directory = std::env::current_dir().unwrap_or_default();
        let answer = cx.prompt_for_new_path(&directory, Some(&format!("{name}.{extension}")));
        cx.spawn_in(window, async move |this, cx| {
            let answer = answer.await;
            this.update(cx, |this, cx| match answer {
                Ok(Ok(Some(path))) => then(this, path, cx),
                Ok(Err(error)) => this.report_failure(error, cx),
                _ => {} // cancelled
            })
        })
        .detach();
    }

    /// Ask for an existing file, then hand it to `then`.
    fn open_file(
        &mut self,
        prompt: &'static str,
        window: &mut Window,
        cx: &mut Context<Self>,
        then: impl FnOnce(&mut Self, PathBuf, &mut Context<Self>) + 'static,
    ) {
        let answer = cx.prompt_for_paths(PathPromptOptions {
            files: true,
            directories: false,
            multiple: false,
            prompt: Some(prompt.into()),
        });
        cx.spawn_in(window, async move |this, cx| {
            let answer = answer.await;
            this.update(cx, |this, cx| match answer {
                Ok(Ok(Some(paths))) => {
                    if let Some(path) = paths.into_iter().next() {
                        then(this, path, cx);
                    }
                }
                Ok(Err(error)) => this.report_failure(error, cx),
                _ => {} // cancelled
            })
        })
        .detach();
    }

    fn report_failure(&mut self, error: impl std::fmt::Display, cx: &mut Context<Self>) {
        self.notice = Some(Notice::Failed(error.to_string()));
        cx.notify();
    }

    pub(super) fn pick_mesh(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        self.open_file("Use as obstacle", window, cx, |this, path, cx| {
            this.change_options(|o| o.mesh = Some(path), cx);
        });
    }

    pub(super) fn export_vtk(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        self.save_as("vtk", window, cx, |this, path, _| {
            this.worker.send(Command::ExportVtk(path));
        });
    }

    pub(super) fn save_checkpoint(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        self.save_as("npy", window, cx, |this, path, _| {
            this.worker.send(Command::SaveCheckpoint(path));
        });
    }

    pub(super) fn load_checkpoint(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        self.open_file("Restore", window, cx, |this, path, _| {
            this.worker.send(Command::LoadCheckpoint(path));
        });
    }

    pub(super) fn export_png(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        self.save_as("png", window, cx, |this, path, cx| {
            this.notice = Some(match this.write_png(&path) {
                Ok(()) => Notice::Done(format!("Exported {}", path.display())),
                Err(error) => Notice::Failed(error.to_string()),
            });
            cx.notify();
        });
    }

    /// Write the field as an image at least 512 pixels wide or high.
    fn write_png(&self, path: &Path) -> image::ImageResult<()> {
        let (Some(frame), Some(picture)) = (&self.frame, &self.picture) else { return Ok(()) };
        let small = field::render(&frame.slice, picture.map, picture.range);
        let scale = 512u32.div_ceil(small.width().max(small.height()));
        let (width, height) = (small.width() * scale, small.height() * scale);
        let nearest = image::imageops::FilterType::Nearest;
        image::imageops::resize(&small, width, height, nearest)
            .save_with_format(path, image::ImageFormat::Png)
    }

    // --- Field view ---

    fn probe_at(&mut self, position: Option<Point<Pixels>>, cx: &mut Context<Self>) {
        let probe = self.frame.as_ref().zip(position).and_then(|(frame, position)| {
            let cells = [frame.slice.na, frame.slice.nb];
            viewport::cell_at(position, self.image_bounds.get(), cells)
        });
        if probe != self.probe {
            self.probe = probe;
            cx.notify();
        }
    }

    fn toolbar(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let running = self.is_running();
        let (icon, label) =
            if running { (IconName::Pause, "Pause") } else { (IconName::Play, "Run") };
        let idle = self.frame.is_none();
        h_flex()
            .gap_2()
            .child(
                Button::new("run")
                    .primary()
                    .small()
                    .w(px(84.))
                    .icon(icon)
                    .label(label)
                    .disabled(idle)
                    .on_click(cx.listener(|this, _, _, cx| this.toggle_run(cx))),
            )
            .children([1, 100].map(|steps| {
                Button::new(SharedString::from(format!("step-{steps}")))
                    .outline()
                    .small()
                    .label(format!("+{steps}"))
                    .tooltip("Pause and advance by this many iterations")
                    .disabled(idle)
                    .on_click(cx.listener(move |this, _, _, cx| this.step(steps, cx)))
            }))
            .child(
                Button::new("reset")
                    .outline()
                    .small()
                    .icon(IconName::RotateCcw)
                    .label("Reset")
                    .on_click(cx.listener(|this, _, _, cx| this.rebuild(cx))),
            )
            .child(div().flex_1())
            .child(
                Switch::new("arrows").small().checked(self.show_arrows).label("Arrows").on_change(
                    cx.listener(|this, checked: &bool, _, cx| {
                        this.show_arrows = *checked;
                        this.redraw(cx);
                    }),
                ),
            )
            .child(div().w(px(150.)).child(
                Select::new(&self.field_select).id("field").small().accessibility_label("Field"),
            ))
            .child(
                div().w(px(120.)).child(
                    Select::new(&self.map_select)
                        .id("color-map")
                        .small()
                        .accessibility_label("Color map"),
                ),
            )
    }

    /// Slice selection, for 3D simulations.
    fn slice_bar(&self, cx: &mut Context<Self>) -> Option<impl IntoElement + use<>> {
        let frame = self.frame.as_ref().filter(|f| f.dims[2] > 1)?;
        let axes = [(Axis::X, "x"), (Axis::Y, "y"), (Axis::Z, "z")];
        let name = axes[frame.axis as usize].1;
        Some(
            h_flex()
                .gap_4()
                .items_end()
                .child(choices(
                    "Slice across",
                    axes.map(|(axis, name)| Choice::new(axis, name)),
                    frame.axis,
                    cx,
                    |this, axis, _, cx| this.show(View { axis, ..this.view.clone() }, cx),
                ))
                .child(div().w(px(220.)).pb_1().child(
                    Slider::new(&self.position_slider).accessibility_label("Slice position"),
                ))
                .child(readout("slice", format!("{name} = {}", frame.index))),
        )
    }

    fn field_view(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let content = match (&self.picture, &self.frame) {
            (Some(picture), Some(frame)) => {
                let cells = [frame.slice.na, frame.slice.nb];
                let (image, arrows) = (picture.image.clone(), picture.arrows.clone());
                let (shared, probe) = (self.image_bounds.clone(), self.probe);
                let marker = cx.theme().foreground;
                canvas(
                    move |bounds, _, _| {
                        let bounds = viewport::fit(bounds, cells);
                        shared.set(bounds);
                        bounds
                    },
                    move |_, bounds, window, _| {
                        viewport::paint_field(image, bounds, cells, window);
                        if !arrows.is_empty() {
                            viewport::paint_arrows(&arrows, bounds, cells, window);
                        }
                        if let Some(cell) = probe {
                            viewport::paint_marker(cell, bounds, cells, marker, window);
                        }
                    },
                )
                .size_full()
                .into_any_element()
            }
            _ => v_flex()
                .size_full()
                .items_center()
                .justify_center()
                .child(muted(cx).child("No simulation to show"))
                .into_any_element(),
        };
        div()
            .id("field-view")
            .flex_1()
            .min_h_0()
            .on_mouse_move(cx.listener(|this, event: &MouseMoveEvent, _, cx| {
                this.probe_at(Some(event.position), cx);
            }))
            .on_hover(cx.listener(|this, inside: &bool, _, cx| {
                if !inside {
                    this.probe_at(None, cx);
                }
            }))
            .child(content)
            .test_support()
    }

    /// The colour scale, and the value under the cursor.
    fn scale_bar(&self, cx: &mut Context<Self>) -> Option<impl IntoElement + use<>> {
        let (picture, frame) = (self.picture.as_ref()?, self.frame.as_ref()?);
        let [a, b] = plane_axes(frame.axis);
        let probe = match self.probe {
            Some([i, j]) if i < frame.slice.na && j < frame.slice.nb => {
                let value = number(frame.slice.at(i, j));
                format!("{a} = {i}, {b} = {j}: {} = {value}", frame.field)
            }
            _ => "Point at the field to read values".into(),
        };
        let map = picture.map;
        Some(
            h_flex()
                .gap_2()
                .text_xs()
                .child(frame.field.clone())
                .child(muted(cx).child(number(picture.range.0)))
                .child(
                    canvas(
                        |_, _, _| (),
                        move |bounds, (), window, _| viewport::paint_scale(map, bounds, window),
                    )
                    .w(px(200.))
                    .h(px(10.)),
                )
                .child(muted(cx).child(number(picture.range.1)))
                .child(div().flex_1())
                .child(readout("probe", probe)),
        )
    }

    fn notice_bar(&self, cx: &mut Context<Self>) -> Option<impl IntoElement + use<>> {
        let (icon, color, text) = match self.notice.as_ref()? {
            Notice::Done(text) => (IconName::CircleCheck, cx.theme().success, text),
            Notice::Failed(text) => (IconName::TriangleAlert, cx.theme().danger, text),
        };
        Some(
            h_flex()
                .gap_2()
                .p_2()
                .rounded(cx.theme().radius)
                .border_1()
                .border_color(color)
                .child(Icon::new(icon).text_color(color))
                .child(div().flex_1().min_w_0().child(readout("notice", text.clone())))
                .child(
                    Button::new("dismiss")
                        .ghost()
                        .xsmall()
                        .icon(IconName::X)
                        .tooltip("Dismiss")
                        .on_click(cx.listener(|this, _, _, cx| {
                            this.notice = None;
                            cx.notify();
                        })),
                ),
        )
    }
}

fn slider_state(param: &Param) -> SliderState {
    let (min, max) = (param.min as f32, param.max as f32);
    let state = SliderState::new().max(max).min(min);
    let state = match param.scale {
        Scale::Integer => state.step(1.),
        Scale::Linear => state.step((max - min) / 1000.),
        Scale::Log => state.step(min / 100.).mapping(ValueMapping::Logarithmic),
    };
    state.default_value(param.default as f32)
}

impl Render for Simulator {
    fn render(&mut self, _: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        h_flex()
            .size_full()
            .items_stretch()
            .child(self.controls(cx))
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .p_4()
                    .gap_3()
                    .child(self.toolbar(cx))
                    .children(self.slice_bar(cx))
                    .children(self.notice_bar(cx))
                    .child(self.field_view(cx))
                    .children(self.scale_bar(cx)),
            )
            .child(self.inspector(cx))
    }
}
