//! Extract curl from Valve's incoming parent-space bones before any remapping.
use crate::filter::Hand;

// Ignore the former global Native fingers override, retaining the user's
// group, hybrid and thumb settings in the low four bits.
pub fn effective(mode: u32) -> u32 {
    mode & 15
}

// Per-hand ring/pinky mapping lives in ring-pinky-mapping.txt:
// "FRAME_RING_PINKY_MAPPING_1 <left> <right> <global-or>".
// curl-mode.txt bit 4 stays the OR of both hands so an older driver
// (which only knows the global bit) still maps both hands instead of
// rejecting the mode. The stored global-or lets us tell an external
// global toggle (old UI, enable/disable scripts) apart from the split
// setting: if bit 4 no longer matches it, both hands follow bit 4.
pub fn parse_pair_mapping(text: &str) -> Option<(u32, bool)> {
    let mut words = text.split_whitespace();
    if words.next()? != "FRAME_RING_PINKY_MAPPING_1" {
        return None;
    }
    let left = words.next()?;
    let right = words.next()?;
    let global = words.next()?;
    if words.next().is_some() || ![left, right, global].iter().all(|v| matches!(*v, "0" | "1")) {
        return None;
    }
    let mask = u32::from(left == "1") | (u32::from(right == "1") << 1);
    // The stored global bit must be the OR of the two hands.
    if (global == "1") != (mask != 0) {
        return None;
    }
    Some((mask, global == "1"))
}

pub fn pair_mapping_mask(mode: u32, saved: Option<(u32, bool)>) -> u32 {
    let global = mode & 4 != 0;
    match saved {
        Some((mask, stored_global)) if stored_global == global => mask,
        _ => if global { 3 } else { 0 },
    }
}

pub fn side_mode(mode: u32, side: usize, pair_mask: u32) -> u32 {
    let mode = effective(mode);
    if pair_mask & (1 << side) != 0 {
        mode | 4
    } else {
        mode & !4
    }
}

// A steady capacitance, even zero, is valid. Only estimate missing fingers.
// Report the actual native sources, excluding any unresolvable joints.
pub fn fill_missing(
    target: &mut [Option<f32>; 5],
    mode: u32,
    estimate: impl FnOnce() -> [Option<f32>; 4],
) -> u32 {
    let mut mask = 0;
    for i in 0..4 {
        let enabled = if i < 2 { mode & 3 != 0 } else { mode & 4 != 0 };
        if enabled && target[i + 1].is_none() {
            mask |= 1 << i;
        }
    }
    if mask != 0 {
        for (i, value) in estimate().into_iter().enumerate() {
            if mask & (1 << i) != 0 {
                target[i + 1] = value.filter(|v| (0.0..=1.0).contains(v));
                if target[i + 1].is_none() {
                    mask &= !(1 << i);
                }
            }
        }
    }
    mask
}

fn dot(a: [f32; 4], b: [f32; 4]) -> f32 {
    a.into_iter().zip(b).map(|(x, y)| x * y).sum()
}

/// Invert the normalized quaternion blend by projecting onto the open/fist
/// plane. Treat q and -q identically. Weight joints by their useful excursion
/// so a nearly motionless joint cannot amplify jitter.
pub fn curls(input: &Hand, open: &Hand, fist: &Hand) -> [Option<f32>; 4] {
    std::array::from_fn(|finger| {
        let base = 7 + finger * 5;
        let (mut sum, mut weights) = (0., 0.);
        for i in base..base + 3 {
            let (a, b, q) = (open[i].q, fist[i].q, input[i].q);
            let aa = dot(a, a);
            let bb = dot(b, b);
            let ab = dot(a, b);
            let weight = aa * bb - ab * ab;
            if weight < 0.002 {
                continue;
            }
            let qa = dot(q, a);
            let qb = dot(q, b);
            let x = bb * qa - ab * qb;
            let y = (aa * qb - ab * qa) * ab.signum();
            if (x + y).abs() < weight * 0.25 {
                continue;
            }
            sum += weight * (y / (x + y)).clamp(0., 1.);
            weights += weight;
        }
        if weights > 0. {
            Some(sum / weights)
        } else {
            None
        }
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{filter::Bone, poses};
    #[test]
    fn caps_first_including_zero_with_independent_fallback() {
        let mut v = [Some(0.3), Some(0.), None, Some(0.6), None];
        assert_eq!(
            fill_missing(&mut v, 13, || [Some(1.), Some(0.7), Some(1.), Some(0.4)]),
            10
        );
        assert_eq!(v, [Some(0.3), Some(0.), Some(0.7), Some(0.6), Some(0.4)]);
        assert_eq!(fill_missing(&mut v, 13, || panic!()), 0);
        let mut missing = [None; 5];
        assert_eq!(
            fill_missing(&mut missing, 13, || [
                None,
                Some(f32::NAN),
                Some(1.1),
                Some(-0.1)
            ]),
            0
        );
        assert_eq!(missing, [None; 5]);
        assert_eq!(fill_missing(&mut missing, 8, || panic!()), 0);
        assert_eq!(
            fill_missing(&mut missing, 1, || [Some(0.4), None, Some(0.8), Some(0.9)]),
            1
        );
        assert_eq!(missing, [None, Some(0.4), None, None, None]);
        assert_eq!(fill_missing(&mut missing, 4, || [Some(1.); 4]), 12);
        assert_eq!(missing, [None, Some(0.4), None, Some(1.), Some(1.)]);
        for mode in [0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14] {
            assert_eq!(effective(mode | 16), mode);
        }
    }
    #[test]
    fn pair_mapping_split_and_legacy_fallback() {
        // Legacy global setting: no file, both hands follow bit 4.
        assert_eq!(pair_mapping_mask(13, None), 3);
        assert_eq!(pair_mapping_mask(9, None), 0);
        // Split setting with matching global-or.
        let split = parse_pair_mapping("FRAME_RING_PINKY_MAPPING_1 0 1 1\n");
        assert_eq!(split, Some((2, true)));
        assert_eq!(pair_mapping_mask(13, split), 2);
        assert_eq!(side_mode(13, 0, 2), 9);
        assert_eq!(side_mode(13, 1, 2), 13);
        // External global toggle off: both hands follow bit 4, and the
        // split returns when the global bit is restored (disable/enable).
        assert_eq!(pair_mapping_mask(9, split), 0);
        assert_eq!(pair_mapping_mask(13, split), 2);
        // Both off, then a legacy global-on: both hands on.
        let off = parse_pair_mapping("FRAME_RING_PINKY_MAPPING_1 0 0 0");
        assert_eq!(pair_mapping_mask(13, off), 3);
        // Malformed files fall back to the global bit.
        for bad in [
            "",
            "FRAME_RING_PINKY_MAPPING_1 0 1 0",
            "FRAME_RING_PINKY_MAPPING_1 2 1 1",
            "FRAME_RING_PINKY_MAPPING_1 0 1 1 junk",
            "FRAME_RING_PINKY_MAPPING_2 0 1 1",
        ] {
            assert_eq!(parse_pair_mapping(bad), None);
            assert_eq!(pair_mapping_mask(13, parse_pair_mapping(bad)), 3);
        }
    }

    #[test]
    fn round_trip_sign_flip_and_independent_joints() {
        let open = [Bone {
            pos: [0., 0., 0., 1.],
            q: [1., 0., 0., 0.],
        }; 31];
        let mut fist = open;
        for i in 0..4 {
            for j in 0..3 {
                let (s, c) = (0.35 + 0.23 * j as f32).sin_cos();
                fist[7 + i * 5 + j].q = [c, 0., 0., s];
            }
        }
        for n in 0..=100 {
            let x = n as f32 / 100.;
            let mut raw = open;
            let expected = [x, 1. - x, 0.25, 0.75];
            poses::pose(
                &mut raw,
                &open,
                &fist,
                [None, Some(x), Some(1. - x), Some(0.25), Some(0.75)],
            );
            raw[8].q = raw[8].q.map(|v| -v);
            raw[2].q = [0., 0., 0., 1.];
            for (actual, want) in curls(&raw, &open, &fist).into_iter().zip(expected) {
                assert!((actual.unwrap() - want).abs() < 0.00001);
            }
        }
        assert_eq!(curls(&open, &open, &open), [None; 4]);
    }
}
