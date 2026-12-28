//! The studio window: a header, and one tab each for simulating and validating.

mod chart;
mod controls;
mod inspector;
mod simulator;
mod validation;
mod viewport;

use gpui_kit::assets::{AllAssets, IconName};
use gpui_kit::component::button::{Button, ButtonVariants as _};
use gpui_kit::component::tab::{Tab, TabBar};
use gpui_kit::component::{ActiveTheme as _, Selectable as _, Sizable as _, Theme, ThemeMode};
use gpui_kit::component::{h_flex, v_flex};
use gpui_kit::prelude::*;
use gpui_kit::{
    AnyElement, App, Bounds, Context, Div, Entity, SharedString, TestSupportExt as _, Window,
    WindowBounds, WindowOptions, div, px, size,
};

pub use simulator::Simulator;
pub use validation::Validation;

/// Open the studio and run until its window is closed.
pub fn open() {
    gpui_kit::application().with_assets(AllAssets).run(|cx| {
        gpui_kit::init(cx);
        cx.on_window_closed(|cx, _| cx.quit()).detach();
        let bounds = Bounds::centered(None, size(px(1360.), px(860.)), cx);
        let options = WindowOptions {
            window_bounds: Some(WindowBounds::Windowed(bounds)),
            window_min_size: Some(size(px(1040.), px(640.))),
            titlebar: Some(gpui_kit::TitlebarOptions {
                title: Some("Cyberfluids Studio".into()),
                ..Default::default()
            }),
            app_id: Some("cyberfluids-studio".into()),
            ..Default::default()
        };
        gpui_kit::open_window(options, cx, |window, cx| cx.new(|cx| Studio::new(window, cx)))
            .detach_and_log_err(cx);
    });
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Page {
    Simulate,
    Validate,
}

/// Root view of the window.
pub struct Studio {
    pub page: Page,
    pub simulator: Entity<Simulator>,
    pub validation: Entity<Validation>,
}

impl Studio {
    pub fn new(window: &mut Window, cx: &mut Context<Self>) -> Self {
        Self {
            page: Page::Simulate,
            simulator: cx.new(|cx| Simulator::new(window, cx)),
            validation: cx.new(|_| Validation::default()),
        }
    }

    fn header(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let dark = cx.theme().mode.is_dark();
        let (icon, mode) = if dark {
            (IconName::Sun, ThemeMode::Light)
        } else {
            (IconName::Moon, ThemeMode::Dark)
        };
        h_flex()
            .px_4()
            .py_2()
            .gap_4()
            .border_b_1()
            .border_color(cx.theme().border)
            .child(div().font_weight(gpui_kit::FontWeight::SEMIBOLD).child("Cyberfluids Studio"))
            .child(
                TabBar::new("pages")
                    .segmented()
                    .selected_index(self.page as usize)
                    .on_click(cx.listener(|this, index: &usize, _, cx| {
                        this.page = if *index == 0 { Page::Simulate } else { Page::Validate };
                        cx.notify();
                    }))
                    .child(Tab::new().label("Simulate"))
                    .child(Tab::new().label("Validate")),
            )
            .child(div().flex_1())
            .child(muted(cx).child(format!("engine {}", cyberfluids::version())))
            .child(
                Button::new("theme")
                    .ghost()
                    .small()
                    .icon(icon)
                    .tooltip("Switch between light and dark")
                    .on_click(move |_, window, cx| Theme::change(mode, Some(window), cx)),
            )
    }
}

impl Render for Studio {
    fn render(&mut self, _: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        v_flex()
            .size_full()
            .bg(cx.theme().background)
            .text_color(cx.theme().foreground)
            .text_sm()
            .child(self.header(cx))
            .child(div().flex_1().min_h_0().child(match self.page {
                Page::Simulate => self.simulator.clone().into_any_element(),
                Page::Validate => self.validation.clone().into_any_element(),
            }))
    }
}

// --- Pieces shared by the panels -----------------------------------------------------

/// Secondary text.
fn muted(cx: &App) -> Div {
    div().text_xs().text_color(cx.theme().muted_foreground)
}

/// A titled group of controls.
fn section(title: &'static str, cx: &App) -> Div {
    v_flex().gap_2().child(
        div()
            .text_xs()
            .font_weight(gpui_kit::FontWeight::SEMIBOLD)
            .text_color(cx.theme().muted_foreground)
            .child(title),
    )
}

/// One option of a [`choices`] row.
struct Choice<T> {
    value: T,
    label: &'static str,
    /// Why the option cannot be picked, if it cannot.
    unavailable: Option<&'static str>,
}

impl<T> Choice<T> {
    fn new(value: T, label: &'static str) -> Self {
        Self { value, label, unavailable: None }
    }

    fn unless(mut self, available: bool, reason: &'static str) -> Self {
        self.unavailable = (!available).then_some(reason);
        self
    }
}

/// A labelled row of mutually exclusive buttons. Buttons get the id `label`-`index`.
fn choices<T: Copy + PartialEq + 'static, V: 'static>(
    label: &'static str,
    options: impl IntoIterator<Item = Choice<T>>,
    selected: T,
    cx: &mut Context<V>,
    pick: impl Fn(&mut V, T, &mut Window, &mut Context<V>) + Clone + 'static,
) -> AnyElement {
    let buttons: Vec<_> = options
        .into_iter()
        .enumerate()
        .map(|(i, option)| {
            let pick = pick.clone();
            let value = option.value;
            Button::new(SharedString::from(format!("{label}-{i}")))
                .outline()
                .xsmall()
                .label(option.label)
                .selected(value == selected)
                .map(|button| match option.unavailable {
                    Some(reason) => {
                        gpui_kit::component::Disableable::disabled(button, true).tooltip(reason)
                    }
                    None => button,
                })
                .on_click(cx.listener(move |this, _, window, cx| pick(this, value, window, cx)))
        })
        .collect();
    v_flex()
        .gap_1()
        .child(muted(cx).child(label))
        .child(h_flex().gap_1().flex_wrap().children(buttons))
        .into_any_element()
}

/// Text that tests can look up by `id`.
fn readout(id: &'static str, text: impl Into<SharedString>) -> impl IntoElement {
    let text = text.into();
    div().id(id).aria_label(text.clone()).child(text).test_support()
}
