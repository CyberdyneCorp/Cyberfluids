//! Left panel: which scenario to simulate, and how.

use cyberfluids::{Backend, Collision};
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants as _};
use gpui_kit::component::scroll::ScrollableElement as _;
use gpui_kit::component::slider::Slider;
use gpui_kit::component::{
    ActiveTheme as _, Disableable as _, Selectable as _, Sizable as _, h_flex, v_flex,
};
use gpui_kit::prelude::*;
use gpui_kit::{AnyElement, Context, SharedString, div, px};

use super::simulator::Simulator;
use super::{Choice, choices, muted, readout, section};
use crate::checks::number;
use crate::scenario::{Scale, Scenario, omega};

/// Relaxation rates above this are prone to instability.
const RISKY_OMEGA: f64 = 1.95;

impl Simulator {
    pub(super) fn controls(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        v_flex()
            .w(px(256.))
            .h_full()
            .flex_none()
            .border_r_1()
            .border_color(cx.theme().border)
            .child(
                div().size_full().overflow_y_scrollbar().child(
                    v_flex()
                        .p_4()
                        .gap_5()
                        .child(self.scenario_list(cx))
                        .child(self.parameters(cx))
                        .children(self.option_rows(cx)),
                ),
            )
    }

    fn scenario_list(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let buttons = Scenario::ALL.map(|scenario| {
            Button::new(SharedString::from(format!("scenario-{scenario:?}")))
                .ghost()
                .small()
                .w_full()
                .accessibility_label(scenario.title())
                .child(div().w_full().child(scenario.title()))
                .selected(scenario == self.scenario)
                .on_click(cx.listener(move |this, _, _, cx| this.select_scenario(scenario, cx)))
        });
        section("Scenario", cx)
            .child(v_flex().gap_0p5().children(buttons))
            .child(muted(cx).child(self.scenario.hint()))
    }

    fn parameters(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let rows = self.sliders.iter().zip(&self.values).map(|(slider, value)| {
            let label = slider.param.label;
            v_flex()
                .gap_1()
                .child(
                    h_flex().justify_between().child(label).child(readout(label, number(*value))),
                )
                .child(Slider::new(&slider.state).accessibility_label(label))
        });
        section("Parameters", cx).gap_3().children(rows).children(self.relaxation(cx)).child(
            Button::new("defaults")
                .outline()
                .xsmall()
                .label("Restore defaults")
                .on_click(cx.listener(|this, _, _, cx| this.reset_parameters(cx))),
        )
    }

    /// The relaxation rate that follows from the parameters, unless it is one of them.
    fn relaxation(&self, cx: &Context<Self>) -> Option<AnyElement> {
        if self.scenario.params().iter().any(|p| p.label == "Relaxation rate") {
            return None;
        }
        let omega = omega(&self.setup())?;
        let text = format!("Relaxation rate {omega:.3}");
        Some(if omega > RISKY_OMEGA {
            div()
                .text_xs()
                .text_color(cx.theme().warning)
                .child(format!("{text}: close to 2, may become unstable"))
                .into_any_element()
        } else {
            muted(cx).child(text).into_any_element()
        })
    }

    fn option_rows(&self, cx: &mut Context<Self>) -> Vec<AnyElement> {
        let mut rows = Vec::new();
        if self.scenario.has_collision() {
            rows.push(choices(
                "Collision model",
                [
                    Choice::new(Collision::Bgk, "BGK"),
                    Choice::new(Collision::Trt, "TRT"),
                    Choice::new(Collision::Mrt, "MRT"),
                    Choice::new(Collision::Regularized, "Regularized"),
                ],
                self.options.collision,
                cx,
                |this, collision, _, cx| this.change_options(|o| o.collision = collision, cx),
            ));
        }
        if self.scenario.has_mesh() {
            rows.push(self.obstacle(cx).into_any_element());
        }
        if self.scenario.has_backend() {
            let backend = |value, label| {
                Choice::new(value, label).unless(
                    self.backends.contains(&value),
                    "Not built into this library, or no device present",
                )
            };
            rows.push(choices(
                "Run on",
                [
                    backend(Backend::Cpu, "CPU"),
                    backend(Backend::Cuda, "CUDA"),
                    backend(Backend::OpenCl, "OpenCL"),
                ],
                self.options.backend,
                cx,
                |this, backend, _, cx| this.change_options(|o| o.backend = backend, cx),
            ));
        }
        rows
    }

    fn obstacle(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let mesh = self.options.mesh.as_ref();
        let name = mesh.and_then(|p| p.file_name()).map(|n| n.to_string_lossy().into_owned());
        let available = cyberfluids::geometry_available();
        v_flex()
            .gap_1()
            .child(muted(cx).child("Obstacle"))
            .child(readout("obstacle", name.unwrap_or_else(|| "Sphere".into())))
            .child(
                h_flex()
                    .gap_1()
                    .child(
                        Button::new("mesh")
                            .outline()
                            .xsmall()
                            .icon(IconName::FolderOpen)
                            .label("Load STL")
                            .disabled(!available)
                            .when(!available, |b| {
                                b.tooltip("Needs a library built with CYBERFLUIDS_GEOMETRY")
                            })
                            .on_click(cx.listener(|this, _, window, cx| {
                                this.pick_mesh(window, cx);
                            })),
                    )
                    .children(mesh.map(|_| {
                        Button::new("sphere").outline().xsmall().label("Use sphere").on_click(
                            cx.listener(|this, _, _, cx| {
                                this.change_options(|o| o.mesh = None, cx);
                            }),
                        )
                    })),
            )
    }
}

impl crate::scenario::Param {
    /// Round a slider position to a value that reads well.
    pub fn snap(&self, value: f64) -> f64 {
        let rounded = match self.scale {
            Scale::Integer => value.round(),
            Scale::Linear | Scale::Log => {
                // Three significant digits.
                let digit = 10f64.powf(value.abs().max(1e-30).log10().floor() - 2.0);
                (value / digit).round() * digit
            }
        };
        rounded.clamp(self.min, self.max)
    }
}

#[cfg(test)]
mod tests {
    use crate::scenario::Scenario;

    #[test]
    fn parameters_snap_to_readable_values_within_range() {
        let [size, reynolds, _] = Scenario::Cavity2D.params() else { panic!() };
        assert_eq!(size.snap(127.6), 128.0);
        assert!((reynolds.snap(398.107) - 398.0).abs() < 1e-9);
        assert_eq!(reynolds.snap(2000.0), 1000.0);
    }
}
