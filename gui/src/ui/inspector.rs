//! Right panel: progress, diagnostics, charts and files.

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants as _};
use gpui_kit::component::scroll::ScrollableElement as _;
use gpui_kit::component::{
    ActiveTheme as _, Disableable as _, Selectable as _, Sizable as _, h_flex, v_flex,
};
use gpui_kit::prelude::*;
use gpui_kit::{Context, Div, SharedString, Window, div, px};

use super::simulator::Simulator;
use super::{muted, readout, section};
use crate::checks::number;
use crate::worker::Frame;

type FileAction = fn(&mut Simulator, &mut Window, &mut Context<Simulator>);

impl Simulator {
    pub(super) fn inspector(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let content = self.frame.as_deref().map(|frame| {
            v_flex()
                .p_4()
                .gap_5()
                .child(self.status(frame, cx))
                .child(self.diagnostics(frame, cx))
                .child(section("Over time", cx).child(self.history_chart.clone()))
                .child(
                    section("Profile", cx)
                        .child(muted(cx).child(frame.profile.name.clone()))
                        .child(self.profile_chart.clone()),
                )
                .child(self.files(frame, cx))
        });
        div()
            .w(px(300.))
            .h_full()
            .flex_none()
            .border_l_1()
            .border_color(cx.theme().border)
            .child(div().size_full().overflow_y_scrollbar().children(content))
    }

    fn status(&self, frame: &Frame, cx: &Context<Self>) -> Div {
        let grid: Vec<_> = frame.dims.iter().filter(|n| **n > 1).map(usize::to_string).collect();
        section("Simulation", cx)
            .child(row("Model", self.scenario.model()))
            .child(row("Grid", grid.join(" x ")))
            .child(
                h_flex()
                    .justify_between()
                    .child("Step")
                    .child(readout("steps", frame.steps.to_string())),
            )
            .child(row("Speed", format!("{:.1} MLUPS", frame.mlups)))
    }

    /// Current values. Clicking one plots it over time.
    fn diagnostics(&self, frame: &Frame, cx: &mut Context<Self>) -> Div {
        let rows = frame.diagnostics.iter().enumerate().map(|(i, (name, value))| {
            Button::new(SharedString::from(format!("diagnostic-{i}")))
                .ghost()
                .xsmall()
                .w_full()
                .selected(i == self.tracked)
                .accessibility_label(format!("{name}: {}", number(*value)))
                .child(
                    h_flex().w_full().justify_between().child(name.clone()).child(number(*value)),
                )
                .on_click(cx.listener(move |this, _, _, cx| {
                    this.tracked = i;
                    this.update_charts(cx);
                    cx.notify();
                }))
        });
        section("Diagnostics", cx).child(v_flex().gap_0p5().children(rows))
    }

    fn files(&self, frame: &Frame, cx: &mut Context<Self>) -> Div {
        let can_checkpoint = frame.supports_checkpoints;
        let button = |id, icon: IconName, label, enabled: bool, action: FileAction| {
            Button::new(id)
                .outline()
                .xsmall()
                .icon(icon)
                .label(label)
                .disabled(!enabled)
                .when(!enabled, |b| b.tooltip("This solver has no checkpoints"))
                .on_click(cx.listener(move |this, _, window, cx| action(this, window, cx)))
        };
        let exports = h_flex()
            .gap_1()
            .child(button("png", IconName::Image, "Image", true, Self::export_png))
            .child(button("vtk", IconName::Download, "VTK", true, Self::export_vtk));
        let checkpoints = h_flex()
            .gap_1()
            .child(button(
                "save-checkpoint",
                IconName::Save,
                "Save checkpoint",
                can_checkpoint,
                Self::save_checkpoint,
            ))
            .child(button(
                "load-checkpoint",
                IconName::Upload,
                "Restore",
                can_checkpoint,
                Self::load_checkpoint,
            ));
        section("Files", cx).child(exports).child(checkpoints)
    }
}

fn row(label: &'static str, value: impl Into<SharedString>) -> impl IntoElement {
    h_flex().justify_between().gap_3().child(label).child(value.into())
}
