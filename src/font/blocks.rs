// SPDX-License-Identifier: MIT
//
// kmscon - Block Elements and Box Drawing
//
// Copyright (c) 2026 Red Hat.
// Author: Jocelyn Falempe <jfalempe@redhat.com>
//
// The Unicode Block Elements (U+2580 to U+259F) and Box Drawing (U+2500 to
// U+257F) are drawn directly, without using the font backend. This way they
// always fill the whole cell, so they join seamlessly with their neighbours,
// whatever the font in use.
//
// The glyph is an 8-bit alpha bitmap of one cell, without padding between the
// rows. Strokes are clipped to the cell, so even very small cells, where a
// heavy or double stroke is thicker than the cell, are drawn safely.

use std::ffi::c_uint;
use std::ops::RangeInclusive;
use std::slice;

const BLOCKS: RangeInclusive<u32> = 0x2580..=0x259f;
const BOX: RangeInclusive<u32> = 0x2500..=0x257f;
const ARCS: RangeInclusive<u32> = 0x256d..=0x2570;
const DIAGONALS: RangeInclusive<u32> = 0x2571..=0x2573;

/// Samples per pixel, in each direction, for the antialiased arcs and diagonals
const SUPERSAMPLING: u32 = 4;

/// The weight of one arm of a Box Drawing symbol. The order matters: a double
/// arm is the widest.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
enum Weight {
    None = 0,
    Light = 1,
    Heavy = 2,
    Double = 3,
}

impl Weight {
    /// The stroke thickness, in light strokes. A double arm is two light
    /// strokes with a light gap between them.
    fn strokes(self) -> u32 {
        self as u32
    }

    fn is_some(self) -> bool {
        self != Weight::None
    }
}

/// The four arms of a Box Drawing symbol, from the centre of the cell to its
/// edges.
#[derive(Clone, Copy, Debug)]
struct Arms {
    up: Weight,
    right: Weight,
    down: Weight,
    left: Weight,
}

impl Arms {
    fn has_double(self) -> bool {
        [self.up, self.right, self.down, self.left].contains(&Weight::Double)
    }
}

/// The arms of the Box Drawing symbol @ch, all None for the dashes, arcs and
/// diagonals, which are drawn differently.
fn box_arms(ch: u32) -> Arms {
    const N: Weight = Weight::None;
    const L: Weight = Weight::Light;
    const H: Weight = Weight::Heavy;
    const D: Weight = Weight::Double;

    let (up, right, down, left) = match ch {
        0x2500 => (N, L, N, L), // ─
        0x2501 => (N, H, N, H), // ━
        0x2502 => (L, N, L, N), // │
        0x2503 => (H, N, H, N), // ┃
        0x250c => (N, L, L, N), // ┌
        0x250d => (N, H, L, N), // ┍
        0x250e => (N, L, H, N), // ┎
        0x250f => (N, H, H, N), // ┏
        0x2510 => (N, N, L, L), // ┐
        0x2511 => (N, N, L, H), // ┑
        0x2512 => (N, N, H, L), // ┒
        0x2513 => (N, N, H, H), // ┓
        0x2514 => (L, L, N, N), // └
        0x2515 => (L, H, N, N), // ┕
        0x2516 => (H, L, N, N), // ┖
        0x2517 => (H, H, N, N), // ┗
        0x2518 => (L, N, N, L), // ┘
        0x2519 => (L, N, N, H), // ┙
        0x251a => (H, N, N, L), // ┚
        0x251b => (H, N, N, H), // ┛
        0x251c => (L, L, L, N), // ├
        0x251d => (L, H, L, N), // ┝
        0x251e => (H, L, L, N), // ┞
        0x251f => (L, L, H, N), // ┟
        0x2520 => (H, L, H, N), // ┠
        0x2521 => (H, H, L, N), // ┡
        0x2522 => (L, H, H, N), // ┢
        0x2523 => (H, H, H, N), // ┣
        0x2524 => (L, N, L, L), // ┤
        0x2525 => (L, N, L, H), // ┥
        0x2526 => (H, N, L, L), // ┦
        0x2527 => (L, N, H, L), // ┧
        0x2528 => (H, N, H, L), // ┨
        0x2529 => (H, N, L, H), // ┩
        0x252a => (L, N, H, H), // ┪
        0x252b => (H, N, H, H), // ┫
        0x252c => (N, L, L, L), // ┬
        0x252d => (N, L, L, H), // ┭
        0x252e => (N, H, L, L), // ┮
        0x252f => (N, H, L, H), // ┯
        0x2530 => (N, L, H, L), // ┰
        0x2531 => (N, L, H, H), // ┱
        0x2532 => (N, H, H, L), // ┲
        0x2533 => (N, H, H, H), // ┳
        0x2534 => (L, L, N, L), // ┴
        0x2535 => (L, L, N, H), // ┵
        0x2536 => (L, H, N, L), // ┶
        0x2537 => (L, H, N, H), // ┷
        0x2538 => (H, L, N, L), // ┸
        0x2539 => (H, L, N, H), // ┹
        0x253a => (H, H, N, L), // ┺
        0x253b => (H, H, N, H), // ┻
        0x253c => (L, L, L, L), // ┼
        0x253d => (L, L, L, H), // ┽
        0x253e => (L, H, L, L), // ┾
        0x253f => (L, H, L, H), // ┿
        0x2540 => (H, L, L, L), // ╀
        0x2541 => (L, L, H, L), // ╁
        0x2542 => (H, L, H, L), // ╂
        0x2543 => (H, L, L, H), // ╃
        0x2544 => (H, H, L, L), // ╄
        0x2545 => (L, L, H, H), // ╅
        0x2546 => (L, H, H, L), // ╆
        0x2547 => (H, H, L, H), // ╇
        0x2548 => (L, H, H, H), // ╈
        0x2549 => (H, L, H, H), // ╉
        0x254a => (H, H, H, L), // ╊
        0x254b => (H, H, H, H), // ╋
        0x2550 => (N, D, N, D), // ═
        0x2551 => (D, N, D, N), // ║
        0x2552 => (N, D, L, N), // ╒
        0x2553 => (N, L, D, N), // ╓
        0x2554 => (N, D, D, N), // ╔
        0x2555 => (N, N, L, D), // ╕
        0x2556 => (N, N, D, L), // ╖
        0x2557 => (N, N, D, D), // ╗
        0x2558 => (L, D, N, N), // ╘
        0x2559 => (D, L, N, N), // ╙
        0x255a => (D, D, N, N), // ╚
        0x255b => (L, N, N, D), // ╛
        0x255c => (D, N, N, L), // ╜
        0x255d => (D, N, N, D), // ╝
        0x255e => (L, D, L, N), // ╞
        0x255f => (D, L, D, N), // ╟
        0x2560 => (D, D, D, N), // ╠
        0x2561 => (L, N, L, D), // ╡
        0x2562 => (D, N, D, L), // ╢
        0x2563 => (D, N, D, D), // ╣
        0x2564 => (N, D, L, D), // ╤
        0x2565 => (N, L, D, L), // ╥
        0x2566 => (N, D, D, D), // ╦
        0x2567 => (L, D, N, D), // ╧
        0x2568 => (D, L, N, L), // ╨
        0x2569 => (D, D, N, D), // ╩
        0x256a => (L, D, L, D), // ╪
        0x256b => (D, L, D, L), // ╫
        0x256c => (D, D, D, D), // ╬
        0x2574 => (N, N, N, L), // ╴
        0x2575 => (L, N, N, N), // ╵
        0x2576 => (N, L, N, N), // ╶
        0x2577 => (N, N, L, N), // ╷
        0x2578 => (N, N, N, H), // ╸
        0x2579 => (H, N, N, N), // ╹
        0x257a => (N, H, N, N), // ╺
        0x257b => (N, N, H, N), // ╻
        0x257c => (N, H, N, L), // ╼
        0x257d => (L, N, H, N), // ╽
        0x257e => (N, L, N, H), // ╾
        0x257f => (H, N, L, N), // ╿
        _ => (N, N, N, N),
    };
    Arms { up, right, down, left }
}

const QUAD_UL: u8 = 0x1;
const QUAD_UR: u8 = 0x2;
const QUAD_LL: u8 = 0x4;
const QUAD_LR: u8 = 0x8;

/// Quadrants from U+2596 to U+259F
const QUADRANTS: [u8; 10] = [
    QUAD_LL,                     // ▖
    QUAD_LR,                     // ▗
    QUAD_UL,                     // ▘
    QUAD_UL | QUAD_LL | QUAD_LR, // ▙
    QUAD_UL | QUAD_LR,           // ▚
    QUAD_UL | QUAD_UR | QUAD_LL, // ▛
    QUAD_UL | QUAD_UR | QUAD_LR, // ▜
    QUAD_UR,                     // ▝
    QUAD_UR | QUAD_LL,           // ▞
    QUAD_UR | QUAD_LL | QUAD_LR, // ▟
];

/// Returns n eighths of size, rounded, and at least one pixel
fn eighths(size: u32, n: u32) -> u32 {
    ((size * n + 4) / 8).max(1)
}

/// The thickness of a light stroke: one eighth of the cell width, rounded,
/// and at least one pixel. It also sets the other strokes, so that the
/// horizontal and vertical lines have the same thickness.
fn light_thickness(cell_width: u32) -> u32 {
    eighths(cell_width, 1)
}

/// The start of a stroke of @thickness centred in @cell_size
fn stroke_start(cell_size: u32, thickness: u32) -> u32 {
    cell_size.saturating_sub(thickness) / 2
}

/// Where the strokes of an arm cross the cell. A double arm has two strokes,
/// the other weights have a single one, so low and high are the same.
#[derive(Clone, Copy)]
struct CrossSection {
    low_start: u32,
    low_end: u32,
    high_start: u32,
    high_end: u32,
}

impl CrossSection {
    fn new(cell_size: u32, light_thickness: u32, weight: Weight) -> CrossSection {
        match weight {
            Weight::None => {
                let mid = cell_size / 2;
                CrossSection { low_start: mid, low_end: mid, high_start: mid, high_end: mid }
            }
            Weight::Double => {
                let start = stroke_start(cell_size, 3 * light_thickness);
                CrossSection {
                    low_start: start,
                    low_end: start + light_thickness,
                    high_start: start + 2 * light_thickness,
                    high_end: start + 3 * light_thickness,
                }
            }
            Weight::Light | Weight::Heavy => {
                let thickness = weight.strokes() * light_thickness;
                let start = stroke_start(cell_size, thickness);
                CrossSection {
                    low_start: start,
                    low_end: start + thickness,
                    high_start: start,
                    high_end: start + thickness,
                }
            }
        }
    }
}

/// Whether the stroke of an arm goes through the far stroke of a double
/// perpendicular line, or stops at its near stroke, so that the corners and
/// tees of double lines are open.
fn double_arm_stroke_reaches_far(
    arm: Weight,
    opposite: Weight,
    perpendicular_low: Weight,
    perpendicular_high: Weight,
    high_stroke: bool,
) -> bool {
    let perpendicular_is_double = perpendicular_low == Weight::Double || perpendicular_high == Weight::Double;
    let perpendicular_runs_through = perpendicular_low.is_some() && perpendicular_high.is_some();

    if !perpendicular_is_double {
        true
    } else if perpendicular_runs_through {
        arm != Weight::Double && opposite.is_some()
    } else if arm != Weight::Double {
        true
    } else {
        high_stroke != perpendicular_high.is_some()
    }
}

/// A glyph being drawn, one byte of alpha per pixel
struct Canvas<'a> {
    width: u32,
    height: u32,
    data: &'a mut [u8],
}

impl Canvas<'_> {
    /// Fills the rectangle from (x0, y0) included to (x1, y1) excluded,
    /// clipped to the cell.
    fn fill(&mut self, x0: u32, y0: u32, x1: u32, y1: u32, val: u8) {
        let x1 = x1.min(self.width);
        let y1 = y1.min(self.height);
        if x0 >= x1 || y0 >= y1 {
            return;
        }
        for y in y0..y1 {
            let row = (y * self.width) as usize;
            self.data[row + x0 as usize..row + x1 as usize].fill(val);
        }
    }

    fn draw_quadrants(&mut self, quad: u8) {
        let (w, h) = (self.width, self.height);

        if quad & QUAD_UL != 0 {
            self.fill(0, 0, w / 2, h / 2, 0xff);
        }
        if quad & QUAD_UR != 0 {
            self.fill(w / 2, 0, w, h / 2, 0xff);
        }
        if quad & QUAD_LL != 0 {
            self.fill(0, h / 2, w / 2, h, 0xff);
        }
        if quad & QUAD_LR != 0 {
            self.fill(w / 2, h / 2, w, h, 0xff);
        }
    }

    fn draw_block(&mut self, ch: u32) {
        let (w, h) = (self.width, self.height);

        match ch {
            // ▀ Upper Half Block
            0x2580 => self.fill(0, 0, w, h / 2, 0xff),
            // ▁ to █ Lower One Eighth Block to Full Block
            0x2581..=0x2588 => self.fill(0, h - eighths(h, ch - 0x2580), w, h, 0xff),
            // ▉ to ▏ Left Seven Eighths Block to Left One Eighth Block
            0x2589..=0x258f => self.fill(0, 0, eighths(w, 0x2590 - ch), h, 0xff),
            // ▐ Right Half Block
            0x2590 => self.fill(w / 2, 0, w, h, 0xff),
            // ░ Light Shade
            0x2591 => self.fill(0, 0, w, h, 0x40),
            // ▒ Medium Shade
            0x2592 => self.fill(0, 0, w, h, 0x80),
            // ▓ Dark Shade
            0x2593 => self.fill(0, 0, w, h, 0xc0),
            // ▔ Upper One Eighth Block
            0x2594 => self.fill(0, 0, w, eighths(h, 1), 0xff),
            // ▕ Right One Eighth Block
            0x2595 => self.fill(w - eighths(w, 1), 0, w, h, 0xff),
            // ▖ to ▟ Quadrants
            _ => self.draw_quadrants(QUADRANTS[(ch - 0x2596) as usize]),
        }
    }

    fn draw_box(&mut self, ch: u32) {
        let arms = box_arms(ch);

        if ARCS.contains(&ch) {
            self.draw_arc(ch);
        } else if DIAGONALS.contains(&ch) {
            self.draw_diagonal(ch);
        } else if is_dashed(ch) {
            self.draw_dashes(ch);
        } else if arms.has_double() {
            self.draw_lines_with_doubles(arms);
        } else {
            self.draw_lines(arms);
        }
    }

    /// Draws the light and heavy lines. Each arm goes from the edge of the
    /// cell to the far side of the widest perpendicular arm, so the strokes
    /// overlap at the centre without a notch.
    fn draw_lines(&mut self, arms: Arms) {
        let (w, h) = (self.width, self.height);
        let light = light_thickness(w);
        let up = arms.up.strokes() * light;
        let right = arms.right.strokes() * light;
        let down = arms.down.strokes() * light;
        let left = arms.left.strokes() * light;
        let horizontal_band = right.max(left);
        let vertical_band = up.max(down);
        let (horizontal_top, horizontal_bottom) = if horizontal_band != 0 {
            let top = stroke_start(h, horizontal_band);
            (top, top + horizontal_band)
        } else {
            (h / 2, h / 2)
        };
        let (vertical_left, vertical_right) = if vertical_band != 0 {
            let left = stroke_start(w, vertical_band);
            (left, left + vertical_band)
        } else {
            (w / 2, w / 2)
        };

        if up != 0 {
            let x = stroke_start(w, up);
            self.fill(x, 0, x + up, horizontal_bottom, 0xff);
        }
        if down != 0 {
            let x = stroke_start(w, down);
            self.fill(x, horizontal_top, x + down, h, 0xff);
        }
        if left != 0 {
            let y = stroke_start(h, left);
            self.fill(0, y, vertical_right, y + left, 0xff);
        }
        if right != 0 {
            let y = stroke_start(h, right);
            self.fill(vertical_left, y, w, y + right, 0xff);
        }
    }

    /// Draws one arm of a symbol with double lines. @horizontal is for the
    /// left and right arms, and @on_high_side for the right and down arms.
    fn draw_double_arm(
        &mut self,
        horizontal: bool,
        on_high_side: bool,
        arm: Weight,
        opposite: Weight,
        perpendicular_low: Weight,
        perpendicular_high: Weight,
    ) {
        if !arm.is_some() {
            return;
        }
        let (along_size, across_size) = if horizontal { (self.width, self.height) } else { (self.height, self.width) };
        let light = light_thickness(self.width);
        let arm_section = CrossSection::new(across_size, light, arm);
        let perpendicular_section = CrossSection::new(along_size, light, perpendicular_low.max(perpendicular_high));
        let stroke_count = if arm == Weight::Double { 2 } else { 1 };

        for stroke in 0..stroke_count {
            let high_stroke = stroke == 1;
            let (across_start, across_end) = if high_stroke {
                (arm_section.high_start, arm_section.high_end)
            } else {
                (arm_section.low_start, arm_section.low_end)
            };
            let reaches_far =
                double_arm_stroke_reaches_far(arm, opposite, perpendicular_low, perpendicular_high, high_stroke);
            let (along_start, along_end) = if on_high_side {
                let start =
                    if reaches_far { perpendicular_section.low_start } else { perpendicular_section.high_start };
                (start, along_size)
            } else {
                let end = if reaches_far { perpendicular_section.high_end } else { perpendicular_section.low_end };
                (0, end)
            };
            if horizontal {
                self.fill(along_start, across_start, along_end, across_end, 0xff);
            } else {
                self.fill(across_start, along_start, across_end, along_end, 0xff);
            }
        }
    }

    fn draw_lines_with_doubles(&mut self, arms: Arms) {
        let Arms { up, right, down, left } = arms;

        self.draw_double_arm(false, false, up, down, left, right);
        self.draw_double_arm(false, true, down, up, left, right);
        self.draw_double_arm(true, false, left, right, up, down);
        self.draw_double_arm(true, true, right, left, up, down);
    }

    /// Draws the dashed lines. The dashes are centred in equal slots, so they
    /// tile evenly with the neighbouring cells.
    fn draw_dashes(&mut self, ch: u32) {
        let (w, h) = (self.width, self.height);
        let pattern = if ch >= 0x254c { ch - 0x254c } else { ch - 0x2504 };
        let dash_count = if ch >= 0x254c {
            2
        } else if pattern < 4 {
            3
        } else {
            4
        };
        let vertical = pattern & 0x2 != 0;
        let weight = if pattern & 0x1 != 0 { Weight::Heavy } else { Weight::Light };
        let thickness = weight.strokes() * light_thickness(w);
        let length = if vertical { h } else { w };
        let start = stroke_start(if vertical { w } else { h }, thickness);

        for dash in 0..dash_count {
            let dash_start = ((4 * dash + 1) * length + 2 * dash_count) / (4 * dash_count);
            let mut dash_end = ((4 * dash + 3) * length + 2 * dash_count) / (4 * dash_count);
            if dash_end <= dash_start {
                dash_end = dash_start + 1;
            }
            if vertical {
                self.fill(start, dash_start, start + thickness, dash_end, 0xff);
            } else {
                self.fill(dash_start, start, dash_end, start + thickness, 0xff);
            }
        }
    }

    /// Sets each pixel to the fraction of its samples that are covered, for
    /// antialiased shapes. The pixels with no covered sample are unchanged.
    fn rasterise(&mut self, covered: impl Fn(f64, f64) -> bool) {
        const SAMPLES: u32 = SUPERSAMPLING * SUPERSAMPLING;
        let offset = |i: u32| (f64::from(i) + 0.5) / f64::from(SUPERSAMPLING);

        for y in 0..self.height {
            for x in 0..self.width {
                let mut count = 0;
                for row in 0..SUPERSAMPLING {
                    for column in 0..SUPERSAMPLING {
                        if covered(f64::from(x) + offset(column), f64::from(y) + offset(row)) {
                            count += 1;
                        }
                    }
                }
                if count != 0 {
                    self.data[(y * self.width + x) as usize] = (count * 0xff / SAMPLES) as u8;
                }
            }
        }
    }

    /// Draws the rounded corners: a quarter circle, tangent to the light
    /// strokes that continue to the edges of the cell.
    fn draw_arc(&mut self, ch: u32) {
        let (w, h) = (f64::from(self.width), f64::from(self.height));
        let thickness = light_thickness(self.width);
        let half_thickness = f64::from(thickness) / 2.0;
        let stroke_center_x = f64::from(stroke_start(self.width, thickness)) + half_thickness;
        let stroke_center_y = f64::from(stroke_start(self.height, thickness)) + half_thickness;
        let toward_right = if ch == 0x256d || ch == 0x2570 { 1.0 } else { -1.0 };
        let toward_down = if ch == 0x256d || ch == 0x256e { 1.0 } else { -1.0 };
        let room_horizontally = if toward_right > 0.0 { w - stroke_center_x } else { stroke_center_x };
        let room_vertically = if toward_down > 0.0 { h - stroke_center_y } else { stroke_center_y };
        let radius = room_horizontally.min(room_vertically);
        let circle_x = stroke_center_x + toward_right * radius;
        let circle_y = stroke_center_y + toward_down * radius;
        let inner_radius = if radius > half_thickness { radius - half_thickness } else { 0.0 };
        let outer_radius = radius + half_thickness;

        self.rasterise(|x, y| {
            let beyond_horizontally = (x - circle_x) * toward_right >= 0.0;
            let beyond_vertically = (y - circle_y) * toward_down >= 0.0;

            match (beyond_horizontally, beyond_vertically) {
                (true, false) => within_half_thickness(y - stroke_center_y, half_thickness),
                (false, true) => within_half_thickness(x - stroke_center_x, half_thickness),
                (true, true) => false,
                (false, false) => {
                    let distance_squared = (x - circle_x) * (x - circle_x) + (y - circle_y) * (y - circle_y);
                    distance_squared >= inner_radius * inner_radius && distance_squared <= outer_radius * outer_radius
                }
            }
        });
    }

    /// Draws the diagonals, from corner to corner, so they continue into the
    /// neighbouring cells.
    fn draw_diagonal(&mut self, ch: u32) {
        let (w, h) = (f64::from(self.width), f64::from(self.height));
        let half_thickness = f64::from(light_thickness(self.width)) / 2.0;
        let rising = ch != 0x2572;
        let falling = ch != 0x2571;
        let reach_squared = half_thickness * half_thickness * (w * w + h * h);

        self.rasterise(|x, y| {
            let rising_offset = h * x + w * y - w * h;
            let falling_offset = h * x - w * y;

            (rising && rising_offset * rising_offset <= reach_squared)
                || (falling && falling_offset * falling_offset <= reach_squared)
        });
    }
}

fn within_half_thickness(offset: f64, half_thickness: f64) -> bool {
    (-half_thickness..=half_thickness).contains(&offset)
}

fn is_dashed(ch: u32) -> bool {
    (0x2504..=0x250b).contains(&ch) || (0x254c..=0x254f).contains(&ch)
}

/// Returns true if @ch is a Block Element or Box Drawing symbol, drawn by
/// draw().
pub fn has_glyph(ch: u32) -> bool {
    BLOCKS.contains(&ch) || BOX.contains(&ch)
}

/// Draws @ch in @data, a @width x @height cell with one byte per pixel.
///
/// Returns false, and leaves @data unchanged, if @ch isn't drawn here or the
/// cell is empty.
///
/// # Panics
///
/// If @data is shorter than @width * @height.
pub fn draw(ch: u32, width: u32, height: u32, data: &mut [u8]) -> bool {
    if !has_glyph(ch) || width == 0 || height == 0 {
        return false;
    }
    let data = &mut data[..width as usize * height as usize];
    data.fill(0);

    let mut canvas = Canvas { width, height, data };
    if BOX.contains(&ch) {
        canvas.draw_box(ch);
    } else {
        canvas.draw_block(ch);
    }
    true
}

/// Returns true if @ch is drawn by kmscon_font_blocks_draw().
#[unsafe(no_mangle)]
pub extern "C" fn kmscon_font_blocks_has_glyph(ch: u32) -> bool {
    has_glyph(ch)
}

/// Draws @ch in @data, a @width x @height cell with one byte per pixel.
///
/// Returns false if @ch isn't a Block Element or Box Drawing symbol, or the
/// cell is empty.
///
/// # Safety
///
/// @data must be null or point to @width * @height writable bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn kmscon_font_blocks_draw(ch: u32, width: c_uint, height: c_uint, data: *mut u8) -> bool {
    if data.is_null() || !has_glyph(ch) || width == 0 || height == 0 {
        return false;
    }
    let data = unsafe { slice::from_raw_parts_mut(data, width as usize * height as usize) };
    draw(ch, width, height, data)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The cell sizes of common fonts
    const CELL_SIZES: [(u32, u32); 5] = [(8, 16), (9, 18), (12, 25), (13, 27), (16, 33)];

    struct Glyph {
        width: u32,
        height: u32,
        data: Vec<u8>,
    }

    impl Glyph {
        fn render(width: u32, height: u32, ch: u32) -> Glyph {
            let mut data = vec![0; (width * height) as usize];
            assert!(draw(ch, width, height, &mut data));
            Glyph { width, height, data }
        }

        fn pixel(&self, x: u32, y: u32) -> u8 {
            self.data[(y * self.width + x) as usize]
        }

        fn row(&self, y: u32) -> &[u8] {
            &self.data[(y * self.width) as usize..((y + 1) * self.width) as usize]
        }

        fn column(&self, x: u32) -> Vec<u8> {
            (0..self.height).map(|y| self.pixel(x, y)).collect()
        }

        fn row_has_ink(&self, y: u32) -> bool {
            self.row(y).iter().any(|&p| p != 0)
        }

        fn column_has_ink(&self, x: u32) -> bool {
            (0..self.height).any(|y| self.pixel(x, y) != 0)
        }

        /// Returns the number of runs of rows (or columns) with ink, and the
        /// longest and shortest gaps between them, the gap at both ends
        /// counting as one, as the glyph tiles with its neighbours.
        fn ink_runs(&self, vertical: bool) -> (u32, u32, u32) {
            let length = if vertical { self.height } else { self.width };
            let (mut runs, mut gap, mut leading_gap) = (0, 0, 0);
            let (mut longest, mut shortest) = (0, length);
            let (mut previous_ink, mut seen_ink) = (false, false);

            for position in 0..length {
                let ink = if vertical { self.row_has_ink(position) } else { self.column_has_ink(position) };
                if ink && !previous_ink {
                    runs += 1;
                    if seen_ink {
                        longest = longest.max(gap);
                        shortest = shortest.min(gap);
                    } else {
                        leading_gap = gap;
                    }
                    seen_ink = true;
                    gap = 0;
                }
                if !ink {
                    gap += 1;
                }
                previous_ink = ink;
            }
            gap += leading_gap;
            (runs, longest.max(gap), shortest.min(gap))
        }
    }

    /// FNV-1a hash of all the glyphs, drawn in a @width x @height cell
    fn hash_all(width: u32, height: u32) -> u64 {
        let mut hash: u64 = 0xcbf29ce484222325;
        for ch in 0x2500..=0x259f {
            for &byte in &Glyph::render(width, height, ch).data {
                hash = (hash ^ u64::from(byte)).wrapping_mul(0x100000001b3);
            }
        }
        hash
    }

    /// Checks that the glyphs are unchanged. The hashes come from the C
    /// implementation, with the strokes clipped to the cell.
    #[test]
    fn golden() {
        const GOLDEN: [(u32, u32, u64); 10] = [
            (1, 1, 0x8669b6d646b5d85e),
            (2, 4, 0xa76968f19f238545),
            (6, 12, 0xba9335839a8e7835),
            (8, 16, 0xc4a57fde1e943cc2),
            (9, 18, 0x4b6b63dcb5c0d9c4),
            (12, 25, 0x104bd46e448e0a99),
            (13, 27, 0x93bb5c2068eba538),
            (16, 33, 0xd6d7bd87790664bb),
            (20, 40, 0x16ab2f30249b5eb4),
            (40, 14, 0xd17051b44c6d9d11),
        ];
        for (width, height, hash) in GOLDEN {
            assert_eq!(hash_all(width, height), hash, "{width}x{height}");
        }
    }

    #[test]
    fn tiny_cells() {
        for width in 1..=4 {
            for height in 1..=4 {
                for ch in 0x2500..=0x259f {
                    Glyph::render(width, height, ch);
                }
            }
        }
    }

    #[test]
    fn rejects() {
        let mut data = [0x55; 4];
        assert!(!draw(0x41, 2, 2, &mut data));
        assert!(!draw(0x2500, 0, 2, &mut data));
        assert!(!draw(0x2500, 2, 0, &mut data));
        assert_eq!(data, [0x55; 4]);
        assert!(!unsafe { kmscon_font_blocks_draw(0x2500, 2, 2, std::ptr::null_mut()) });
    }

    #[test]
    fn clears_the_cell() {
        let mut data = [0x55; 4];
        assert!(draw(0x2591, 2, 2, &mut data));
        assert_eq!(data, [0x40; 4]);
        assert!(draw(0x2590, 2, 2, &mut data));
        assert_eq!(data, [0, 0xff, 0, 0xff]);
    }

    #[test]
    fn coverage_of_box_drawing() {
        assert!((0x2500..=0x259f).all(has_glyph));
        assert!(!has_glyph(0x24ff));
        assert!(!has_glyph(0x25a0));
    }

    #[test]
    fn every_box_symbol_has_ink() {
        for (w, h) in CELL_SIZES {
            for ch in BOX {
                let glyph = Glyph::render(w, h, ch);
                assert!(glyph.data.iter().any(|&p| p != 0), "U+{ch:04X} {w}x{h}");
            }
        }
    }

    #[test]
    fn vertical_lines_join_between_rows() {
        const LIGHT_VERTICAL: [u32; 4] = [0x2502, 0x251c, 0x2524, 0x253c];
        const HEAVY_VERTICAL: [u32; 4] = [0x2503, 0x2523, 0x252b, 0x254b];

        for (w, h) in CELL_SIZES {
            let light_trunk = Glyph::render(w, h, 0x2502);
            let heavy_trunk = Glyph::render(w, h, 0x2503);
            let light_corner = Glyph::render(w, h, 0x2514);
            let heavy_corner = Glyph::render(w, h, 0x2517);
            let rounded_corner = Glyph::render(w, h, 0x2570);

            assert!(light_trunk.row_has_ink(0) && light_trunk.row_has_ink(h - 1));
            for (light, heavy) in LIGHT_VERTICAL.into_iter().zip(HEAVY_VERTICAL) {
                let light_tee = Glyph::render(w, h, light);
                let heavy_tee = Glyph::render(w, h, heavy);

                assert_eq!(light_trunk.row(h - 1), light_tee.row(0));
                assert_eq!(light_tee.row(h - 1), light_trunk.row(0));
                assert_eq!(heavy_trunk.row(h - 1), heavy_tee.row(0));
                assert_eq!(heavy_tee.row(h - 1), heavy_trunk.row(0));
            }
            assert_eq!(light_trunk.row(h - 1), light_corner.row(0));
            assert_eq!(heavy_trunk.row(h - 1), heavy_corner.row(0));
            assert_eq!(light_trunk.row(h - 1), rounded_corner.row(0));
        }
    }

    #[test]
    fn horizontal_lines_join_between_columns() {
        for (w, h) in CELL_SIZES {
            let light_line = Glyph::render(w, h, 0x2500);
            let heavy_line = Glyph::render(w, h, 0x2501);
            let light_tee = Glyph::render(w, h, 0x251c);
            let heavy_tee = Glyph::render(w, h, 0x2523);
            let rounded_corner = Glyph::render(w, h, 0x2570);

            assert_eq!(light_tee.column(w - 1), light_line.column(0));
            assert_eq!(heavy_tee.column(w - 1), heavy_line.column(0));
            assert_eq!(rounded_corner.column(w - 1), light_line.column(0));
            assert_eq!(light_line.column(w - 1), light_line.column(0));
        }
    }

    #[test]
    fn dashes_tile_evenly_and_align_with_lines() {
        // (dashed symbol, solid symbol, vertical, dash count)
        const PATTERNS: [(u32, u32, bool, u32); 12] = [
            (0x2504, 0x2500, false, 3),
            (0x2505, 0x2501, false, 3),
            (0x2506, 0x2502, true, 3),
            (0x2507, 0x2503, true, 3),
            (0x2508, 0x2500, false, 4),
            (0x2509, 0x2501, false, 4),
            (0x250a, 0x2502, true, 4),
            (0x250b, 0x2503, true, 4),
            (0x254c, 0x2500, false, 2),
            (0x254d, 0x2501, false, 2),
            (0x254e, 0x2502, true, 2),
            (0x254f, 0x2503, true, 2),
        ];

        for (w, h) in CELL_SIZES {
            for (dashed_ch, solid_ch, vertical, dash_count) in PATTERNS {
                let dashed = Glyph::render(w, h, dashed_ch);
                let solid = Glyph::render(w, h, solid_ch);
                let (runs, longest_gap, shortest_gap) = dashed.ink_runs(vertical);

                assert_eq!(runs, dash_count, "U+{dashed_ch:04X} {w}x{h}");
                assert!(longest_gap - shortest_gap <= 1, "U+{dashed_ch:04X} {w}x{h}");
                if vertical {
                    for y in (0..h).filter(|&y| dashed.row_has_ink(y)) {
                        assert_eq!(dashed.row(y), solid.row(y));
                    }
                } else {
                    for x in (0..w).filter(|&x| dashed.column_has_ink(x)) {
                        assert_eq!(dashed.column(x), solid.column(x));
                    }
                }
            }
        }
    }

    #[test]
    fn double_lines_join_between_cells() {
        const DOUBLE_UP: [u32; 13] =
            [0x2551, 0x2559, 0x255a, 0x255c, 0x255d, 0x255f, 0x2560, 0x2562, 0x2563, 0x2568, 0x2569, 0x256b, 0x256c];
        const DOUBLE_LEFT: [u32; 13] =
            [0x2550, 0x2555, 0x2557, 0x255b, 0x255d, 0x2561, 0x2563, 0x2564, 0x2566, 0x2567, 0x2569, 0x256a, 0x256c];
        const LIGHT_UP: [u32; 6] = [0x2558, 0x255b, 0x255e, 0x2561, 0x2567, 0x256a];
        const LIGHT_LEFT: [u32; 6] = [0x2556, 0x255c, 0x2562, 0x2565, 0x2568, 0x256b];

        for (w, h) in CELL_SIZES {
            let double_vertical = Glyph::render(w, h, 0x2551);
            let double_horizontal = Glyph::render(w, h, 0x2550);
            let light_vertical = Glyph::render(w, h, 0x2502);
            let light_horizontal = Glyph::render(w, h, 0x2500);

            for ch in DOUBLE_UP {
                assert_eq!(double_vertical.row(h - 1), Glyph::render(w, h, ch).row(0), "U+{ch:04X} {w}x{h}");
            }
            for ch in DOUBLE_LEFT {
                assert_eq!(double_horizontal.column(w - 1), Glyph::render(w, h, ch).column(0), "U+{ch:04X} {w}x{h}");
            }
            for ch in LIGHT_UP {
                assert_eq!(light_vertical.row(h - 1), Glyph::render(w, h, ch).row(0), "U+{ch:04X} {w}x{h}");
            }
            for ch in LIGHT_LEFT {
                assert_eq!(light_horizontal.column(w - 1), Glyph::render(w, h, ch).column(0), "U+{ch:04X} {w}x{h}");
            }
        }
    }

    #[test]
    fn double_cross_has_open_centre() {
        for (w, h) in CELL_SIZES {
            let double_cross = Glyph::render(w, h, 0x256c);
            let double_vertical = Glyph::render(w, h, 0x2551);
            let double_horizontal = Glyph::render(w, h, 0x2550);
            let light = light_thickness(w);
            let gap_column = stroke_start(w, 3 * light) + light;
            let gap_row = stroke_start(h, 3 * light) + light;

            for y in 0..h {
                for x in 0..w {
                    if double_cross.pixel(x, y) != 0 {
                        assert!(double_vertical.pixel(x, y) != 0 || double_horizontal.pixel(x, y) != 0);
                    }
                }
            }
            assert_eq!(double_cross.pixel(gap_column, gap_row), 0);
        }
    }

    #[test]
    fn diagonals_continue_into_neighbouring_cells() {
        for (w, h) in CELL_SIZES {
            let rising = Glyph::render(w, h, 0x2571);
            let falling = Glyph::render(w, h, 0x2572);
            let crossing = Glyph::render(w, h, 0x2573);

            assert_ne!(rising.pixel(w - 1, 0), 0);
            assert_eq!(rising.pixel(w - 1, 0), rising.pixel(0, h - 1));
            assert_ne!(falling.pixel(0, 0), 0);
            assert_eq!(falling.pixel(0, 0), falling.pixel(w - 1, h - 1));
            assert_eq!(rising.pixel(0, 0), 0);
            assert_eq!(falling.pixel(w - 1, 0), 0);
            for y in 0..h {
                for x in 0..w {
                    assert!(crossing.pixel(x, y) >= rising.pixel(x, y));
                    assert!(crossing.pixel(x, y) >= falling.pixel(x, y));
                }
            }
        }
    }
}
