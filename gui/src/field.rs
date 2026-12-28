//! Turning field slices into pictures: colour maps, derived fields and sampling.

use cyberfluids::Slice;
use image::RgbaImage;

/// A colour map, interpolated between evenly spaced stops.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ColorMap {
    Viridis,
    Inferno,
    CoolWarm,
    Gray,
}

impl ColorMap {
    pub const ALL: [Self; 4] = [Self::Viridis, Self::Inferno, Self::CoolWarm, Self::Gray];

    pub fn name(self) -> &'static str {
        match self {
            Self::Viridis => "Viridis",
            Self::Inferno => "Inferno",
            Self::CoolWarm => "Cool-warm",
            Self::Gray => "Gray",
        }
    }

    /// Whether the map has a neutral midpoint, which should then represent zero.
    fn is_diverging(self) -> bool {
        self == Self::CoolWarm
    }

    fn stops(self) -> &'static [u32] {
        match self {
            Self::Viridis => &[
                0x440154, 0x482878, 0x3e4989, 0x31688e, 0x26828e, 0x1f9e89, 0x35b779, 0x6ece58,
                0xb5de2b, 0xfde725,
            ],
            Self::Inferno => &[
                0x000004, 0x1b0c41, 0x4a0c6b, 0x781c6d, 0xa52c60, 0xcf4446, 0xed6925, 0xfb9b06,
                0xf7d13d, 0xfcffa4,
            ],
            Self::CoolWarm => &[
                0x3b4cc0, 0x6282ea, 0x8db0fe, 0xb8d0f9, 0xdddddd, 0xf5c4ad, 0xf49a7b, 0xde604d,
                0xb40426,
            ],
            Self::Gray => &[0x101010, 0xf5f5f5],
        }
    }

    /// Colour at `t` in [0, 1]; values outside are clamped.
    pub fn rgb(self, t: f64) -> [u8; 3] {
        let stops = self.stops();
        let position = t.clamp(0.0, 1.0) * (stops.len() - 1) as f64;
        let i = (position as usize).min(stops.len() - 2);
        let mix = position - i as f64;
        let channel = |shift: u32| {
            let from = f64::from(stops[i] >> shift & 0xff);
            let to = f64::from(stops[i + 1] >> shift & 0xff);
            (from + (to - from) * mix).round() as u8
        };
        [channel(16), channel(8), channel(0)]
    }
}

/// The colour map that suits a field unless the user picks another: diverging for
/// quantities with a meaningful sign.
pub fn default_map(field: &str) -> ColorMap {
    match field {
        "ux" | "uy" | "uz" | VORTICITY | "phase (A - B)" => ColorMap::CoolWarm,
        "temperature" => ColorMap::Inferno,
        "solid" => ColorMap::Gray,
        _ => ColorMap::Viridis,
    }
}

/// Values mapped to the ends of the colour scale. Diverging maps are centred on zero
/// when the data has both signs.
pub fn range(slice: &Slice, map: ColorMap) -> (f64, f64) {
    let (lo, hi) = slice
        .values
        .iter()
        .filter(|v| v.is_finite())
        .fold((f64::INFINITY, f64::NEG_INFINITY), |(lo, hi), &v| (lo.min(v), hi.max(v)));
    if lo > hi {
        return (0.0, 0.0);
    }
    if map.is_diverging() && lo < 0.0 && hi > 0.0 {
        let extent = hi.max(-lo);
        return (-extent, extent);
    }
    (lo, hi)
}

/// Colour a slice, one pixel per cell, with the first in-plane axis to the right and
/// the second upwards. Values too uniform to resolve are drawn in the middle colour.
pub fn render(slice: &Slice, map: ColorMap, (lo, hi): (f64, f64)) -> RgbaImage {
    let span = hi - lo;
    let resolvable = span > 1e-12 * lo.abs().max(hi.abs());
    RgbaImage::from_fn(slice.na as u32, slice.nb as u32, |px, py| {
        let v = slice.at(px as usize, slice.nb - 1 - py as usize);
        let [r, g, b] = map.rgb(if resolvable { (v - lo) / span } else { 0.5 });
        image::Rgba([r, g, b, 255])
    })
}

/// Name of the field derived by [`vorticity`].
pub const VORTICITY: &str = "vorticity";

/// Curl of an in-plane velocity (`ua`, `ub`): central differences, one-sided at edges.
pub fn vorticity(ua: &Slice, ub: &Slice) -> Slice {
    let (na, nb) = (ua.na, ua.nb);
    let slope = |i: usize, n: usize, at: &dyn Fn(usize) -> f64| {
        let (lo, hi) = (i.saturating_sub(1), (i + 1).min(n - 1));
        if hi == lo { 0.0 } else { (at(hi) - at(lo)) / (hi - lo) as f64 }
    };
    let mut values = Vec::with_capacity(na * nb);
    for a in 0..na {
        for b in 0..nb {
            let dub_da = slope(a, na, &|i| ub.at(i, b));
            let dua_db = slope(b, nb, &|j| ua.at(a, j));
            values.push(dub_da - dua_db);
        }
    }
    Slice { na, nb, values }
}

/// An arrow in slice coordinates, from tail to head.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Arrow {
    pub from: [f64; 2],
    pub to: [f64; 2],
}

/// Sample about `across` arrows along the longer side, scaled so that the fastest one
/// spans the sample spacing.
pub fn arrows(ua: &Slice, ub: &Slice, across: usize) -> Vec<Arrow> {
    let spacing = (ua.na.max(ua.nb) as f64 / across as f64).max(1.0);
    let samples = |n: usize| {
        let count = (n as f64 / spacing).floor().max(1.0) as usize;
        let offset = 0.5 * (n as f64 - (count - 1) as f64 * spacing);
        (0..count).map(move |i| offset + i as f64 * spacing)
    };
    let cell = |c: f64, n: usize| (c as usize).min(n - 1);
    let sampled: Vec<_> = samples(ua.na)
        .flat_map(|a| samples(ua.nb).map(move |b| [a, b]))
        .map(|[a, b]| {
            let (i, j) = (cell(a, ua.na), cell(b, ua.nb));
            ([a, b], [ua.at(i, j), ub.at(i, j)])
        })
        .collect();
    let fastest = sampled.iter().map(|(_, [u, v])| u.hypot(*v)).fold(0.0, f64::max);
    if !(fastest.is_finite() && fastest > 1e-12) {
        return Vec::new();
    }
    let scale = 0.5 * spacing / fastest;
    sampled
        .into_iter()
        .filter(|(_, [u, v])| u.hypot(*v) > 0.03 * fastest)
        .map(|([a, b], [u, v])| Arrow {
            from: [a - u * scale, b - v * scale],
            to: [a + u * scale, b + v * scale],
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn slice(na: usize, nb: usize, f: impl Fn(f64, f64) -> f64) -> Slice {
        let values = (0..na * nb).map(|i| f((i / nb) as f64, (i % nb) as f64)).collect();
        Slice { na, nb, values }
    }

    #[test]
    fn color_maps_hit_their_end_stops() {
        assert_eq!(ColorMap::Viridis.rgb(0.0), [0x44, 0x01, 0x54]);
        assert_eq!(ColorMap::Viridis.rgb(1.0), [0xfd, 0xe7, 0x25]);
        assert_eq!(ColorMap::Viridis.rgb(7.0), [0xfd, 0xe7, 0x25]);
        assert_eq!(ColorMap::CoolWarm.rgb(0.5), [0xdd, 0xdd, 0xdd]);
    }

    #[test]
    fn diverging_range_is_centred_on_zero() {
        let s = slice(2, 2, |a, b| a * 3.0 - b);
        assert_eq!(range(&s, ColorMap::CoolWarm), (-3.0, 3.0));
        assert_eq!(range(&s, ColorMap::Viridis), (-1.0, 3.0));
    }

    #[test]
    fn image_has_the_second_axis_pointing_up() {
        let s = slice(3, 2, |a, b| a + 10.0 * b); // largest at a = 2, b = 1
        let image = render(&s, ColorMap::Gray, range(&s, ColorMap::Gray));
        assert_eq!(image.dimensions(), (3, 2));
        assert_eq!(image.get_pixel(2, 0).0, [0xf5, 0xf5, 0xf5, 255]);
        assert_eq!(image.get_pixel(0, 1).0, [0x10, 0x10, 0x10, 255]);
    }

    #[test]
    fn rounding_noise_is_not_amplified() {
        let s = slice(4, 4, |a, _| 1.0 + a * 1e-16);
        let image = render(&s, ColorMap::Gray, range(&s, ColorMap::Gray));
        assert!(image.pixels().all(|p| p == image.get_pixel(0, 0)));
    }

    #[test]
    fn vorticity_of_solid_rotation_is_twice_the_rate() {
        let w = vorticity(&slice(6, 5, |_, b| -0.3 * b), &slice(6, 5, |a, _| 0.3 * a));
        assert!(w.values.iter().all(|v| (v - 0.6).abs() < 1e-12));
    }

    #[test]
    fn arrows_follow_the_flow_and_vanish_at_rest() {
        let right = arrows(&slice(40, 20, |_, _| 0.1), &slice(40, 20, |_, _| 0.0), 10);
        assert_eq!(right.len(), 50);
        assert!(right.iter().all(|a| a.to[0] > a.from[0] && a.to[1] == a.from[1]));
        let rest = slice(8, 8, |_, _| 0.0);
        assert!(arrows(&rest, &rest, 4).is_empty());
    }
}
