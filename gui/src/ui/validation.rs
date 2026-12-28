//! The Validate page: runs the validation suite and shows its results.

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants as _};
use gpui_kit::component::scroll::ScrollableElement as _;
use gpui_kit::component::spinner::Spinner;
use gpui_kit::component::{ActiveTheme as _, Disableable as _, Icon, Sizable as _, h_flex, v_flex};
use gpui_kit::prelude::*;
use gpui_kit::{AnyElement, Context, SharedString, Task, Window, div, px};

use super::{muted, readout};
use crate::checks::{self, Check, Outcome};

pub struct Validation {
    /// One entry per check, `None` until it has run.
    outcomes: Vec<Option<Outcome>>,
    /// Checks still to be run; the first one is in progress.
    queue: Vec<usize>,
    /// Dropping it stops after the check in progress.
    runner: Option<Task<()>>,
}

impl Default for Validation {
    fn default() -> Self {
        Self { outcomes: vec![None; checks::ALL.len()], queue: Vec::new(), runner: None }
    }
}

impl Validation {
    pub fn is_running(&self) -> bool {
        self.runner.is_some()
    }

    pub fn outcome(&self, index: usize) -> Option<&Outcome> {
        self.outcomes[index].as_ref()
    }

    /// Run the given checks one after the other, so that each has the whole machine.
    pub fn run(&mut self, queue: Vec<usize>, cx: &mut Context<Self>) {
        for index in &queue {
            self.outcomes[*index] = None;
        }
        self.queue = queue.clone();
        self.runner = Some(cx.spawn(async move |this, cx| {
            for index in queue {
                let check = checks::ALL[index];
                let outcome = cx.background_spawn(async move { check.run() }).await;
                let update = this.update(cx, |this, cx| {
                    this.outcomes[index] = Some(outcome);
                    this.queue.remove(0);
                    cx.notify();
                });
                if update.is_err() {
                    return; // the window was closed
                }
            }
            let _ = this.update(cx, |this, cx| {
                this.runner = None;
                cx.notify();
            });
        }));
        cx.notify();
    }

    fn stop(&mut self, cx: &mut Context<Self>) {
        self.runner = None;
        self.queue.clear();
        cx.notify();
    }

    fn summary(&self) -> String {
        let count =
            |f: fn(&Outcome) -> bool| self.outcomes.iter().flatten().filter(|o| f(o)).count();
        let passed = count(|o| matches!(o, Outcome::Passed(_)));
        let skipped = count(|o| matches!(o, Outcome::Skipped(_)));
        let failed = count(Outcome::is_failure);
        match passed + skipped + failed {
            0 => "Compare every solver with known solutions. The full suite takes a few minutes."
                .into(),
            _ => format!("{passed} passed, {failed} failed, {skipped} skipped"),
        }
    }

    fn header(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let button = if self.is_running() {
            Button::new("stop-checks")
                .outline()
                .small()
                .label("Stop")
                .on_click(cx.listener(|this, _, _, cx| this.stop(cx)))
        } else {
            Button::new("run-checks")
                .primary()
                .small()
                .icon(IconName::Play)
                .label("Run all")
                .on_click(cx.listener(|this, _, _, cx| {
                    this.run((0..checks::ALL.len()).collect(), cx);
                }))
        };
        h_flex().gap_4().child(button).child(readout("summary", self.summary()))
    }

    fn row(&self, index: usize, check: &Check, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let outcome = self.outcomes[index].as_ref();
        let details = outcome.map(Outcome::details).unwrap_or_default();
        h_flex()
            .py_3()
            .gap_3()
            .items_start()
            .border_b_1()
            .border_color(cx.theme().border)
            .child(div().w(px(90.)).child(self.status(index, cx)))
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .child(check.name)
                    .child(muted(cx).child(format!("against {}", check.against))),
            )
            .child(v_flex().w(px(440.)).children(details.into_iter().map(|d| muted(cx).child(d))))
            .child(
                Button::new(SharedString::from(format!("check-{index}")))
                    .ghost()
                    .xsmall()
                    .icon(IconName::Play)
                    .tooltip("Run only this check")
                    .disabled(self.is_running())
                    .on_click(cx.listener(move |this, _, _, cx| this.run(vec![index], cx))),
            )
    }

    fn status(&self, index: usize, cx: &Context<Self>) -> AnyElement {
        let theme = cx.theme();
        let (icon, color, text) = match &self.outcomes[index] {
            Some(Outcome::Passed(_)) => (IconName::CircleCheck, theme.success, "Passed"),
            Some(Outcome::Skipped(_)) => (IconName::CircleMinus, theme.muted_foreground, "Skipped"),
            Some(_) => (IconName::CircleX, theme.danger, "Failed"),
            None if self.queue.first() == Some(&index) => {
                let spinner = Spinner::new().small();
                return h_flex().gap_2().child(spinner).child("Running").into_any_element();
            }
            None if self.queue.contains(&index) => {
                return muted(cx).child("Waiting").into_any_element();
            }
            None => return muted(cx).child("Not run").into_any_element(),
        };
        h_flex()
            .gap_2()
            .child(Icon::new(icon).small().text_color(color))
            .child(text)
            .into_any_element()
    }
}

impl Render for Validation {
    fn render(&mut self, _: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        let rows: Vec<_> =
            checks::ALL.iter().enumerate().map(|(i, c)| self.row(i, c, cx)).collect();
        v_flex().size_full().p_4().gap_3().child(self.header(cx)).child(
            div()
                .flex_1()
                .min_h_0()
                .child(div().size_full().overflow_y_scrollbar().child(v_flex().children(rows))),
        )
    }
}
