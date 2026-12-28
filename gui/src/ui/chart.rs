//! A small line chart over a numeric axis, with a legend and a hover readout.

use std::cell::Cell;
use std::rc::Rc;

use gpui_kit::component::{ActiveTheme as _, h_flex, v_flex};
use gpui_kit::prelude::*;
use gpui_kit::{
    App, Bounds, Context, Hsla, MouseMoveEvent, PathBuilder, Pixels, Point, Window, canvas, div,
    fill, point, px, rgb, size,
};

use super::muted;
use crate::checks::number;

/// One line. Points are ordered by x.
#[derive(Debug, Clone, Default, PartialEq)]
pub struct Series {
    pub name: String,
    pub points: Vec<[f64; 2]>,
}

/// View of up to two series.
#[derive(Default)]
pub struct LineChart {
    x_name: String,
    series: Vec<Series>,
    /// Cursor position as a fraction of the plot width.
    hover: Option<f64>,
    bounds: Rc<Cell<Bounds<Pixels>>>,
}

impl LineChart {
    pub fn set(&mut self, x_name: &str, series: Vec<Series>, cx: &mut Context<Self>) {
        if self.x_name != x_name || self.series != series {
            self.x_name = x_name.into();
            self.series = series;
            cx.notify();
        }
    }

    fn hover_at(&mut self, position: Option<Point<Pixels>>, cx: &mut Context<Self>) {
        let bounds = self.bounds.get();
        self.hover = position
            .filter(|_| bounds.size.width > px(0.))
            .map(|p| f64::from((p.x - bounds.left()) / bounds.size.width).clamp(0.0, 1.0));
        cx.notify();
    }

    /// Series names, or the values under the cursor while hovering.
    fn legend(&self, frame: &Frame, cx: &App) -> impl IntoElement + use<> {
        let x = self.hover.map(|h| frame.x[0] + h * (frame.x[1] - frame.x[0]));
        let nearest = x.and_then(|x| nearest(&self.series.first()?.points, x));
        let entries = self.series.iter().enumerate().map(|(i, series)| {
            let value = nearest
                .and_then(|x| nearest_value(&series.points, x))
                .map(|v| format!(" {}", number(v)))
                .unwrap_or_default();
            h_flex()
                .gap_1()
                .child(div().w_3().h(px(2.)).bg(color(i, cx)))
                .child(format!("{}{value}", series.name))
        });
        h_flex()
            .gap_3()
            .text_xs()
            .children(entries)
            .children(nearest.map(|x| muted(cx).child(format!("at {} {}", self.x_name, number(x)))))
    }
}

/// Data ranges shown by the axes.
#[derive(Clone, Copy)]
struct Frame {
    x: [f64; 2],
    y: [f64; 2],
}

impl Frame {
    /// The range of the data. `None` without at least two distinct x values.
    fn around(series: &[Series]) -> Option<Self> {
        let finite = || series.iter().flat_map(|s| &s.points).filter(|p| p[1].is_finite());
        let extent = |i: usize| {
            finite().fold([f64::INFINITY, f64::NEG_INFINITY], |[lo, hi], p| {
                [lo.min(p[i]), hi.max(p[i])]
            })
        };
        let (x, y) = (extent(0), extent(1));
        (x[1] > x[0]).then_some(Self { x, y })
    }

    fn place(&self, [x, y]: [f64; 2], bounds: Bounds<Pixels>) -> Point<Pixels> {
        let [lo, hi] = self.y;
        // Keep rounding noise around a constant from filling the plot.
        let y = if hi - lo > 1e-9 * lo.abs().max(hi.abs()) { (y - lo) / (hi - lo) } else { 0.5 };
        let x = (x - self.x[0]) / (self.x[1] - self.x[0]);
        point(
            bounds.left() + bounds.size.width * x as f32,
            bounds.bottom() - bounds.size.height * y as f32,
        )
    }
}

/// The x value in `points` closest to `x`.
fn nearest(points: &[[f64; 2]], x: f64) -> Option<f64> {
    points.iter().map(|p| p[0]).min_by(|a, b| (a - x).abs().total_cmp(&(b - x).abs()))
}

fn nearest_value(points: &[[f64; 2]], x: f64) -> Option<f64> {
    points.iter().min_by(|a, b| (a[0] - x).abs().total_cmp(&(b[0] - x).abs())).map(|p| p[1])
}

/// Series colours: blue then orange, chosen per theme to stay distinguishable with
/// colour vision deficiencies.
fn color(series: usize, cx: &App) -> Hsla {
    let hex = match (series, cx.theme().mode.is_dark()) {
        (0, false) => 0x257de0,
        (0, true) => 0x338ced,
        (_, false) => 0xf47230,
        (_, true) => 0xe76624,
    };
    rgb(hex).into()
}

fn paint_line(
    points: &[[f64; 2]],
    frame: Frame,
    bounds: Bounds<Pixels>,
    color: Hsla,
    dashed: bool,
    window: &mut Window,
) {
    let mut builder = PathBuilder::stroke(px(2.));
    if dashed {
        builder = builder.dash_array(&[px(5.), px(4.)]);
    }
    let mut finite = points.iter().filter(|p| p[1].is_finite());
    let Some(first) = finite.next() else { return };
    builder.move_to(frame.place(*first, bounds));
    finite.for_each(|p| builder.line_to(frame.place(*p, bounds)));
    if let Ok(path) = builder.build() {
        window.paint_path(path, color);
    }
}

impl Render for LineChart {
    fn render(&mut self, _: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        let Some(frame) = Frame::around(&self.series) else {
            return v_flex()
                .h(px(150.))
                .justify_center()
                .items_center()
                .child(muted(cx).child("Run the simulation to plot this"))
                .into_any_element();
        };
        let lines: Vec<_> = self
            .series
            .iter()
            .enumerate()
            .map(|(i, s)| (s.points.clone(), color(i, cx), i > 0))
            .collect();
        let (hover, border, cursor) = (self.hover, cx.theme().border, cx.theme().muted_foreground);
        let shared_bounds = self.bounds.clone();
        let plot = canvas(
            move |bounds, _, _| shared_bounds.set(bounds),
            move |bounds, (), window, _| {
                for edge in [bounds.top(), bounds.bottom() - px(1.)] {
                    let line =
                        Bounds::new(point(bounds.left(), edge), size(bounds.size.width, px(1.)));
                    window.paint_quad(fill(line, border));
                }
                if let Some(h) = hover {
                    let x = bounds.left() + bounds.size.width * h as f32;
                    let line =
                        Bounds::new(point(x, bounds.top()), size(px(1.), bounds.size.height));
                    window.paint_quad(fill(line, cursor));
                }
                for (points, color, dashed) in &lines {
                    paint_line(points, frame, bounds, *color, *dashed, window);
                }
            },
        )
        .size_full();
        v_flex()
            .gap_1()
            .child(self.legend(&frame, cx))
            .child(muted(cx).child(number(frame.y[1])))
            .child(
                div()
                    .id("plot")
                    .h(px(110.))
                    .on_mouse_move(cx.listener(|this, event: &MouseMoveEvent, _, cx| {
                        this.hover_at(Some(event.position), cx);
                    }))
                    .on_hover(cx.listener(|this, inside: &bool, _, cx| {
                        if !inside {
                            this.hover_at(None, cx);
                        }
                    }))
                    .child(plot),
            )
            .child(h_flex().justify_between().child(muted(cx).child(number(frame.y[0]))).child(
                muted(cx).child(format!(
                    "{} {} to {}",
                    self.x_name,
                    number(frame.x[0]),
                    number(frame.x[1])
                )),
            ))
            .into_any_element()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn series(points: &[[f64; 2]]) -> Vec<Series> {
        vec![Series { name: "s".into(), points: points.to_vec() }]
    }

    #[test]
    fn a_single_point_has_no_axes() {
        assert!(Frame::around(&series(&[[1.0, 2.0]])).is_none());
        assert!(Frame::around(&[]).is_none());
    }

    #[test]
    fn axes_ignore_values_that_are_not_finite() {
        let frame = Frame::around(&series(&[[0.0, 1.0], [1.0, f64::NAN], [2.0, 3.0]])).unwrap();
        assert_eq!(frame.x, [0.0, 2.0]);
        assert_eq!(frame.y, [1.0, 3.0]);
    }

    #[test]
    fn a_constant_is_drawn_in_the_middle() {
        let frame = Frame::around(&series(&[[0.0, 7.0], [1.0, 7.0 + 1e-14]])).unwrap();
        let bounds = Bounds::new(point(px(0.), px(0.)), size(px(10.), px(100.)));
        assert_eq!(frame.place([1.0, 7.0], bounds), point(px(10.), px(50.)));
    }

    #[test]
    fn hovering_picks_the_closest_point() {
        let points = [[0.0, 5.0], [10.0, 6.0], [20.0, 7.0]];
        assert_eq!(nearest(&points, 13.0), Some(10.0));
        assert_eq!(nearest_value(&points, 16.0), Some(7.0));
    }
}
