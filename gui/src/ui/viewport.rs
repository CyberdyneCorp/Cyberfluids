//! Geometry and painting of the field view.

use std::sync::Arc;

use gpui_kit::{
    Bounds, Corners, Hsla, PathBuilder, Pixels, Point, RenderImage, Window, fill, point, px, rgb,
    size,
};
use image::{Frame, RgbaImage};

use crate::field::{Arrow, ColorMap};

/// Pack an image for the GPU, which expects blue first. Its outermost pixels are
/// repeated once on every side, because scaling blends pixels at the edge with
/// whatever is next to the image in texture memory. [`paint_field`] hides that border.
pub fn to_render_image(image: &RgbaImage) -> Arc<RenderImage> {
    let (width, height) = image.dimensions();
    let mut image = RgbaImage::from_fn(width + 2, height + 2, |x, y| {
        let inside = |v: u32, n: u32| v.saturating_sub(1).min(n - 1);
        *image.get_pixel(inside(x, width), inside(y, height))
    });
    image.pixels_mut().for_each(|p| p.0.swap(0, 2));
    Arc::new(RenderImage::new(vec![Frame::new(image)]))
}

/// The largest centred rectangle within `bounds` that has the aspect ratio `na`:`nb`.
pub fn fit(bounds: Bounds<Pixels>, [na, nb]: [usize; 2]) -> Bounds<Pixels> {
    let (na, nb) = (na as f32, nb as f32);
    let cell = (bounds.size.width / na).min(bounds.size.height / nb);
    let fitted = size(cell * na, cell * nb);
    let margin = (bounds.size - fitted) / 2.;
    Bounds::new(bounds.origin + point(margin.width, margin.height), fitted)
}

/// The cell drawn at `position`, if any.
pub fn cell_at(
    position: Point<Pixels>,
    image: Bounds<Pixels>,
    [na, nb]: [usize; 2],
) -> Option<[usize; 2]> {
    if !image.contains(&position) {
        return None;
    }
    let a = (position.x - image.left()) / image.size.width * na as f32;
    let b = (image.bottom() - position.y) / image.size.height * nb as f32;
    Some([(a as usize).min(na - 1), (b as usize).min(nb - 1)])
}

pub fn paint_field(
    image: Arc<RenderImage>,
    bounds: Bounds<Pixels>,
    [na, _]: [usize; 2],
    window: &mut Window,
) {
    let with_border = bounds.dilate(bounds.size.width / na as f32);
    // Fails only if the image is empty, and then there is nothing to show.
    let _ = window.paint_image(bounds, with_border, Corners::default(), image, 0, false);
}

pub fn paint_arrows(
    arrows: &[Arrow],
    bounds: Bounds<Pixels>,
    [na, nb]: [usize; 2],
    window: &mut Window,
) {
    let place = |[a, b]: [f64; 2]| {
        point(
            bounds.left() + bounds.size.width * (a / na as f64) as f32,
            bounds.bottom() - bounds.size.height * (b / nb as f64) as f32,
        )
    };
    // Dark under light, so that arrows show on every colour.
    for (width, color) in [(3., gpui_kit::black().opacity(0.45)), (1.25, gpui_kit::white())] {
        let mut path = PathBuilder::stroke(px(width));
        for arrow in arrows {
            add_arrow(&mut path, place(arrow.from), place(arrow.to));
        }
        if let Ok(path) = path.build() {
            window.paint_path(path, color);
        }
    }
}

fn add_arrow(path: &mut PathBuilder, from: Point<Pixels>, to: Point<Pixels>) {
    path.move_to(from);
    path.line_to(to);
    let back = (from - to) * 0.35;
    let side = point(-back.y, back.x) * 0.6;
    path.move_to(to + back + side);
    path.line_to(to);
    path.line_to(to + back - side);
}

/// Outline the probed cell.
pub fn paint_marker(
    [a, b]: [usize; 2],
    bounds: Bounds<Pixels>,
    [na, nb]: [usize; 2],
    color: Hsla,
    window: &mut Window,
) {
    let cell = size(bounds.size.width / na as f32, bounds.size.height / nb as f32);
    let origin = point(
        bounds.left() + cell.width * a as f32,
        bounds.bottom() - cell.height * (b + 1) as f32,
    );
    window.paint_quad(gpui_kit::outline(
        Bounds::new(origin, cell).dilate(px(1.)),
        color,
        gpui_kit::BorderStyle::Solid,
    ));
}

/// Paint the colour scale from left to right.
pub fn paint_scale(map: ColorMap, bounds: Bounds<Pixels>, window: &mut Window) {
    const STEPS: u32 = 64;
    let step = bounds.size.width / STEPS as f32;
    for i in 0..STEPS {
        let [r, g, b] = map.rgb(f64::from(i) / f64::from(STEPS - 1)).map(u32::from);
        let origin = point(bounds.left() + step * i as f32, bounds.top());
        // Overlap by a pixel so that no gaps show between the steps.
        let width = if i + 1 < STEPS { step + px(1.) } else { step };
        let quad = Bounds::new(origin, size(width, bounds.size.height));
        window.paint_quad(fill(quad, rgb(r << 16 | g << 8 | b)));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn rect(x: f32, y: f32, w: f32, h: f32) -> Bounds<Pixels> {
        Bounds::new(point(px(x), px(y)), size(px(w), px(h)))
    }

    #[test]
    fn fields_keep_their_aspect_ratio() {
        assert_eq!(fit(rect(0., 0., 400., 400.), [40, 20]), rect(0., 100., 400., 200.));
        assert_eq!(fit(rect(10., 0., 400., 100.), [40, 40]), rect(160., 0., 100., 100.));
    }

    #[test]
    fn probing_counts_cells_from_the_bottom_left() {
        let image = rect(100., 100., 200., 100.);
        let at = |x, y| cell_at(point(px(x), px(y)), image, [20, 10]);
        assert_eq!(at(101., 199.), Some([0, 0]));
        assert_eq!(at(299., 101.), Some([19, 9]));
        assert_eq!(at(99., 150.), None);
    }

    #[test]
    fn images_are_packed_blue_first_with_a_repeated_border() {
        let image = RgbaImage::from_pixel(1, 1, image::Rgba([1, 2, 3, 255]));
        assert_eq!(to_render_image(&image).as_bytes(0).unwrap(), [3, 2, 1, 255].repeat(9));
    }
}
