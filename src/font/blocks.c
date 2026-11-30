/*
 * kmscon - Block Elements
 *
 * Copyright (c) 2026 Red Hat.
 * Author: Jocelyn Falempe <jfalempe@redhat.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files
 * (the "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

/**
 * SECTION:blocks.c
 * @short_description: Block Elements and Box Drawing
 * @include: font.h
 *
 * The Unicode Block Elements (U+2580 to U+259F) and Box Drawing (U+2500 to
 * U+257F) are drawn directly, without using the font backend. This way they
 * always fill the whole cell, so they join seamlessly with their neighbours,
 * whatever the font in use.
 */

#include <stdlib.h>
#include "font.h"

#define BLOCKS_FIRST 0x2580
#define BLOCKS_LAST 0x259f

#define BOX_FIRST 0x2500
#define BOX_LAST 0x257f
#define ARC_FIRST 0x256d
#define ARC_LAST 0x2570
#define DIAGONAL_FIRST 0x2571
#define DIAGONAL_LAST 0x2573
#define COVERAGE_SUPERSAMPLING 4

enum box_stroke_weight {
	BOX_NONE = 0,
	BOX_LIGHT = 1,
	BOX_HEAVY = 2,
	BOX_DOUBLE = 3,
};

#define BOX_ARMS(up, right, down, left)                                                            \
	(uint8_t)(BOX_##up | (BOX_##right << 2) | (BOX_##down << 4) | (BOX_##left << 6))

enum box_arm_shift {
	BOX_ARM_UP = 0,
	BOX_ARM_RIGHT = 2,
	BOX_ARM_DOWN = 4,
	BOX_ARM_LEFT = 6,
};

static const uint8_t box_arms[BOX_LAST - BOX_FIRST + 1] = {
	[0x00] = BOX_ARMS(NONE, LIGHT, NONE, LIGHT),	   // ─
	[0x01] = BOX_ARMS(NONE, HEAVY, NONE, HEAVY),	   // ━
	[0x02] = BOX_ARMS(LIGHT, NONE, LIGHT, NONE),	   // │
	[0x03] = BOX_ARMS(HEAVY, NONE, HEAVY, NONE),	   // ┃
	[0x0c] = BOX_ARMS(NONE, LIGHT, LIGHT, NONE),	   // ┌
	[0x0d] = BOX_ARMS(NONE, HEAVY, LIGHT, NONE),	   // ┍
	[0x0e] = BOX_ARMS(NONE, LIGHT, HEAVY, NONE),	   // ┎
	[0x0f] = BOX_ARMS(NONE, HEAVY, HEAVY, NONE),	   // ┏
	[0x10] = BOX_ARMS(NONE, NONE, LIGHT, LIGHT),	   // ┐
	[0x11] = BOX_ARMS(NONE, NONE, LIGHT, HEAVY),	   // ┑
	[0x12] = BOX_ARMS(NONE, NONE, HEAVY, LIGHT),	   // ┒
	[0x13] = BOX_ARMS(NONE, NONE, HEAVY, HEAVY),	   // ┓
	[0x14] = BOX_ARMS(LIGHT, LIGHT, NONE, NONE),	   // └
	[0x15] = BOX_ARMS(LIGHT, HEAVY, NONE, NONE),	   // ┕
	[0x16] = BOX_ARMS(HEAVY, LIGHT, NONE, NONE),	   // ┖
	[0x17] = BOX_ARMS(HEAVY, HEAVY, NONE, NONE),	   // ┗
	[0x18] = BOX_ARMS(LIGHT, NONE, NONE, LIGHT),	   // ┘
	[0x19] = BOX_ARMS(LIGHT, NONE, NONE, HEAVY),	   // ┙
	[0x1a] = BOX_ARMS(HEAVY, NONE, NONE, LIGHT),	   // ┚
	[0x1b] = BOX_ARMS(HEAVY, NONE, NONE, HEAVY),	   // ┛
	[0x1c] = BOX_ARMS(LIGHT, LIGHT, LIGHT, NONE),	   // ├
	[0x1d] = BOX_ARMS(LIGHT, HEAVY, LIGHT, NONE),	   // ┝
	[0x1e] = BOX_ARMS(HEAVY, LIGHT, LIGHT, NONE),	   // ┞
	[0x1f] = BOX_ARMS(LIGHT, LIGHT, HEAVY, NONE),	   // ┟
	[0x20] = BOX_ARMS(HEAVY, LIGHT, HEAVY, NONE),	   // ┠
	[0x21] = BOX_ARMS(HEAVY, HEAVY, LIGHT, NONE),	   // ┡
	[0x22] = BOX_ARMS(LIGHT, HEAVY, HEAVY, NONE),	   // ┢
	[0x23] = BOX_ARMS(HEAVY, HEAVY, HEAVY, NONE),	   // ┣
	[0x24] = BOX_ARMS(LIGHT, NONE, LIGHT, LIGHT),	   // ┤
	[0x25] = BOX_ARMS(LIGHT, NONE, LIGHT, HEAVY),	   // ┥
	[0x26] = BOX_ARMS(HEAVY, NONE, LIGHT, LIGHT),	   // ┦
	[0x27] = BOX_ARMS(LIGHT, NONE, HEAVY, LIGHT),	   // ┧
	[0x28] = BOX_ARMS(HEAVY, NONE, HEAVY, LIGHT),	   // ┨
	[0x29] = BOX_ARMS(HEAVY, NONE, LIGHT, HEAVY),	   // ┩
	[0x2a] = BOX_ARMS(LIGHT, NONE, HEAVY, HEAVY),	   // ┪
	[0x2b] = BOX_ARMS(HEAVY, NONE, HEAVY, HEAVY),	   // ┫
	[0x2c] = BOX_ARMS(NONE, LIGHT, LIGHT, LIGHT),	   // ┬
	[0x2d] = BOX_ARMS(NONE, LIGHT, LIGHT, HEAVY),	   // ┭
	[0x2e] = BOX_ARMS(NONE, HEAVY, LIGHT, LIGHT),	   // ┮
	[0x2f] = BOX_ARMS(NONE, HEAVY, LIGHT, HEAVY),	   // ┯
	[0x30] = BOX_ARMS(NONE, LIGHT, HEAVY, LIGHT),	   // ┰
	[0x31] = BOX_ARMS(NONE, LIGHT, HEAVY, HEAVY),	   // ┱
	[0x32] = BOX_ARMS(NONE, HEAVY, HEAVY, LIGHT),	   // ┲
	[0x33] = BOX_ARMS(NONE, HEAVY, HEAVY, HEAVY),	   // ┳
	[0x34] = BOX_ARMS(LIGHT, LIGHT, NONE, LIGHT),	   // ┴
	[0x35] = BOX_ARMS(LIGHT, LIGHT, NONE, HEAVY),	   // ┵
	[0x36] = BOX_ARMS(LIGHT, HEAVY, NONE, LIGHT),	   // ┶
	[0x37] = BOX_ARMS(LIGHT, HEAVY, NONE, HEAVY),	   // ┷
	[0x38] = BOX_ARMS(HEAVY, LIGHT, NONE, LIGHT),	   // ┸
	[0x39] = BOX_ARMS(HEAVY, LIGHT, NONE, HEAVY),	   // ┹
	[0x3a] = BOX_ARMS(HEAVY, HEAVY, NONE, LIGHT),	   // ┺
	[0x3b] = BOX_ARMS(HEAVY, HEAVY, NONE, HEAVY),	   // ┻
	[0x3c] = BOX_ARMS(LIGHT, LIGHT, LIGHT, LIGHT),	   // ┼
	[0x3d] = BOX_ARMS(LIGHT, LIGHT, LIGHT, HEAVY),	   // ┽
	[0x3e] = BOX_ARMS(LIGHT, HEAVY, LIGHT, LIGHT),	   // ┾
	[0x3f] = BOX_ARMS(LIGHT, HEAVY, LIGHT, HEAVY),	   // ┿
	[0x40] = BOX_ARMS(HEAVY, LIGHT, LIGHT, LIGHT),	   // ╀
	[0x41] = BOX_ARMS(LIGHT, LIGHT, HEAVY, LIGHT),	   // ╁
	[0x42] = BOX_ARMS(HEAVY, LIGHT, HEAVY, LIGHT),	   // ╂
	[0x43] = BOX_ARMS(HEAVY, LIGHT, LIGHT, HEAVY),	   // ╃
	[0x44] = BOX_ARMS(HEAVY, HEAVY, LIGHT, LIGHT),	   // ╄
	[0x45] = BOX_ARMS(LIGHT, LIGHT, HEAVY, HEAVY),	   // ╅
	[0x46] = BOX_ARMS(LIGHT, HEAVY, HEAVY, LIGHT),	   // ╆
	[0x47] = BOX_ARMS(HEAVY, HEAVY, LIGHT, HEAVY),	   // ╇
	[0x48] = BOX_ARMS(LIGHT, HEAVY, HEAVY, HEAVY),	   // ╈
	[0x49] = BOX_ARMS(HEAVY, LIGHT, HEAVY, HEAVY),	   // ╉
	[0x4a] = BOX_ARMS(HEAVY, HEAVY, HEAVY, LIGHT),	   // ╊
	[0x4b] = BOX_ARMS(HEAVY, HEAVY, HEAVY, HEAVY),	   // ╋
	[0x50] = BOX_ARMS(NONE, DOUBLE, NONE, DOUBLE),	   // ═
	[0x51] = BOX_ARMS(DOUBLE, NONE, DOUBLE, NONE),	   // ║
	[0x52] = BOX_ARMS(NONE, DOUBLE, LIGHT, NONE),	   // ╒
	[0x53] = BOX_ARMS(NONE, LIGHT, DOUBLE, NONE),	   // ╓
	[0x54] = BOX_ARMS(NONE, DOUBLE, DOUBLE, NONE),	   // ╔
	[0x55] = BOX_ARMS(NONE, NONE, LIGHT, DOUBLE),	   // ╕
	[0x56] = BOX_ARMS(NONE, NONE, DOUBLE, LIGHT),	   // ╖
	[0x57] = BOX_ARMS(NONE, NONE, DOUBLE, DOUBLE),	   // ╗
	[0x58] = BOX_ARMS(LIGHT, DOUBLE, NONE, NONE),	   // ╘
	[0x59] = BOX_ARMS(DOUBLE, LIGHT, NONE, NONE),	   // ╙
	[0x5a] = BOX_ARMS(DOUBLE, DOUBLE, NONE, NONE),	   // ╚
	[0x5b] = BOX_ARMS(LIGHT, NONE, NONE, DOUBLE),	   // ╛
	[0x5c] = BOX_ARMS(DOUBLE, NONE, NONE, LIGHT),	   // ╜
	[0x5d] = BOX_ARMS(DOUBLE, NONE, NONE, DOUBLE),	   // ╝
	[0x5e] = BOX_ARMS(LIGHT, DOUBLE, LIGHT, NONE),	   // ╞
	[0x5f] = BOX_ARMS(DOUBLE, LIGHT, DOUBLE, NONE),	   // ╟
	[0x60] = BOX_ARMS(DOUBLE, DOUBLE, DOUBLE, NONE),   // ╠
	[0x61] = BOX_ARMS(LIGHT, NONE, LIGHT, DOUBLE),	   // ╡
	[0x62] = BOX_ARMS(DOUBLE, NONE, DOUBLE, LIGHT),	   // ╢
	[0x63] = BOX_ARMS(DOUBLE, NONE, DOUBLE, DOUBLE),   // ╣
	[0x64] = BOX_ARMS(NONE, DOUBLE, LIGHT, DOUBLE),	   // ╤
	[0x65] = BOX_ARMS(NONE, LIGHT, DOUBLE, LIGHT),	   // ╥
	[0x66] = BOX_ARMS(NONE, DOUBLE, DOUBLE, DOUBLE),   // ╦
	[0x67] = BOX_ARMS(LIGHT, DOUBLE, NONE, DOUBLE),	   // ╧
	[0x68] = BOX_ARMS(DOUBLE, LIGHT, NONE, LIGHT),	   // ╨
	[0x69] = BOX_ARMS(DOUBLE, DOUBLE, NONE, DOUBLE),   // ╩
	[0x6a] = BOX_ARMS(LIGHT, DOUBLE, LIGHT, DOUBLE),   // ╪
	[0x6b] = BOX_ARMS(DOUBLE, LIGHT, DOUBLE, LIGHT),   // ╫
	[0x6c] = BOX_ARMS(DOUBLE, DOUBLE, DOUBLE, DOUBLE), // ╬
	[0x74] = BOX_ARMS(NONE, NONE, NONE, LIGHT),	   // ╴
	[0x75] = BOX_ARMS(LIGHT, NONE, NONE, NONE),	   // ╵
	[0x76] = BOX_ARMS(NONE, LIGHT, NONE, NONE),	   // ╶
	[0x77] = BOX_ARMS(NONE, NONE, LIGHT, NONE),	   // ╷
	[0x78] = BOX_ARMS(NONE, NONE, NONE, HEAVY),	   // ╸
	[0x79] = BOX_ARMS(HEAVY, NONE, NONE, NONE),	   // ╹
	[0x7a] = BOX_ARMS(NONE, HEAVY, NONE, NONE),	   // ╺
	[0x7b] = BOX_ARMS(NONE, NONE, HEAVY, NONE),	   // ╻
	[0x7c] = BOX_ARMS(NONE, HEAVY, NONE, LIGHT),	   // ╼
	[0x7d] = BOX_ARMS(LIGHT, NONE, HEAVY, NONE),	   // ╽
	[0x7e] = BOX_ARMS(NONE, LIGHT, NONE, HEAVY),	   // ╾
	[0x7f] = BOX_ARMS(HEAVY, NONE, LIGHT, NONE),	   // ╿
};

#define QUAD_UL 0x1
#define QUAD_UR 0x2
#define QUAD_LL 0x4
#define QUAD_LR 0x8

/* Quadrants from U+2596 to U+259F */
static const uint8_t quadrants[] = {
	QUAD_LL,		     // ▖
	QUAD_LR,		     // ▗
	QUAD_UL,		     // ▘
	QUAD_UL | QUAD_LL | QUAD_LR, // ▙
	QUAD_UL | QUAD_LR,	     // ▚
	QUAD_UL | QUAD_UR | QUAD_LL, // ▛
	QUAD_UL | QUAD_UR | QUAD_LR, // ▜
	QUAD_UR,		     // ▝
	QUAD_UR | QUAD_LL,	     // ▞
	QUAD_UR | QUAD_LL | QUAD_LR, // ▟
};

/* Returns n eighths of size, rounded, and at least one pixel */
static unsigned int eighths(unsigned int size, unsigned int n)
{
	unsigned int val = (size * n + 4) / 8;

	return val ? val : 1;
}

static void fill(struct kmscon_glyph *glyph, unsigned int x0, unsigned int y0, unsigned int x1,
		 unsigned int y1, uint8_t val)
{
	unsigned int x, y;

	for (y = y0; y < y1; y++)
		for (x = x0; x < x1; x++)
			glyph->buf.data[y * glyph->buf.width + x] = val;
}

static void draw_quadrants(struct kmscon_glyph *glyph, uint8_t quad)
{
	unsigned int w = glyph->buf.width;
	unsigned int h = glyph->buf.height;

	if (quad & QUAD_UL)
		fill(glyph, 0, 0, w / 2, h / 2, 0xff);
	if (quad & QUAD_UR)
		fill(glyph, w / 2, 0, w, h / 2, 0xff);
	if (quad & QUAD_LL)
		fill(glyph, 0, h / 2, w / 2, h, 0xff);
	if (quad & QUAD_LR)
		fill(glyph, w / 2, h / 2, w, h, 0xff);
}

static bool box_is_dashed(uint32_t ch)
{
	return (ch >= 0x2504 && ch <= 0x250b) || (ch >= 0x254c && ch <= 0x254f);
}

static bool box_has_glyph(uint32_t ch)
{
	return ch >= BOX_FIRST && ch <= BOX_LAST;
}

static unsigned int box_arm_weight(uint8_t arms, enum box_arm_shift arm_shift)
{
	return (arms >> arm_shift) & 0x3;
}

static unsigned int box_light_thickness(unsigned int cell_width)
{
	unsigned int thickness = (cell_width + 4) / 8;

	return thickness ? thickness : 1;
}

static unsigned int box_stroke_thickness(unsigned int cell_width, unsigned int weight)
{
	return weight * box_light_thickness(cell_width);
}

static unsigned int box_stroke_start(unsigned int cell_size, unsigned int thickness)
{
	return thickness >= cell_size ? 0 : (cell_size - thickness) / 2;
}

static void draw_box_lines(struct kmscon_glyph *glyph, uint8_t arms)
{
	unsigned int cell_width = glyph->buf.width;
	unsigned int cell_height = glyph->buf.height;
	unsigned int up = box_stroke_thickness(cell_width, box_arm_weight(arms, BOX_ARM_UP));
	unsigned int right = box_stroke_thickness(cell_width, box_arm_weight(arms, BOX_ARM_RIGHT));
	unsigned int down = box_stroke_thickness(cell_width, box_arm_weight(arms, BOX_ARM_DOWN));
	unsigned int left = box_stroke_thickness(cell_width, box_arm_weight(arms, BOX_ARM_LEFT));
	unsigned int horizontal_band = right > left ? right : left;
	unsigned int vertical_band = up > down ? up : down;
	unsigned int horizontal_band_top = box_stroke_start(cell_height, horizontal_band);
	unsigned int horizontal_band_bottom = horizontal_band_top + horizontal_band;
	unsigned int vertical_band_left = box_stroke_start(cell_width, vertical_band);
	unsigned int vertical_band_right = vertical_band_left + vertical_band;

	if (!horizontal_band)
		horizontal_band_top = horizontal_band_bottom = cell_height / 2;
	if (!vertical_band)
		vertical_band_left = vertical_band_right = cell_width / 2;

	if (up)
		fill(glyph, box_stroke_start(cell_width, up), 0,
		     box_stroke_start(cell_width, up) + up, horizontal_band_bottom, 0xff);
	if (down)
		fill(glyph, box_stroke_start(cell_width, down), horizontal_band_top,
		     box_stroke_start(cell_width, down) + down, cell_height, 0xff);
	if (left)
		fill(glyph, 0, box_stroke_start(cell_height, left), vertical_band_right,
		     box_stroke_start(cell_height, left) + left, 0xff);
	if (right)
		fill(glyph, vertical_band_left, box_stroke_start(cell_height, right), cell_width,
		     box_stroke_start(cell_height, right) + right, 0xff);
}

struct box_cross_section {
	unsigned int low_stroke_start;
	unsigned int low_stroke_end;
	unsigned int high_stroke_start;
	unsigned int high_stroke_end;
};

static struct box_cross_section
box_cross_section_for(unsigned int cell_size, unsigned int light_thickness, unsigned int weight)
{
	struct box_cross_section section;
	unsigned int stroke_start;

	if (weight == BOX_NONE) {
		section.low_stroke_start = section.low_stroke_end = cell_size / 2;
		section.high_stroke_start = section.high_stroke_end = cell_size / 2;
	} else if (weight == BOX_DOUBLE) {
		stroke_start = box_stroke_start(cell_size, 3 * light_thickness);
		section.low_stroke_start = stroke_start;
		section.low_stroke_end = stroke_start + light_thickness;
		section.high_stroke_start = stroke_start + 2 * light_thickness;
		section.high_stroke_end = stroke_start + 3 * light_thickness;
	} else {
		stroke_start = box_stroke_start(cell_size, weight * light_thickness);
		section.low_stroke_start = section.high_stroke_start = stroke_start;
		section.low_stroke_end = section.high_stroke_end =
			stroke_start + weight * light_thickness;
	}
	return section;
}

static bool double_arm_stroke_reaches_far(unsigned int arm_weight, unsigned int opposite_weight,
					  unsigned int perpendicular_low_weight,
					  unsigned int perpendicular_high_weight, bool high_stroke)
{
	bool perpendicular_is_double =
		perpendicular_low_weight == BOX_DOUBLE || perpendicular_high_weight == BOX_DOUBLE;
	bool perpendicular_runs_through = perpendicular_low_weight && perpendicular_high_weight;

	if (!perpendicular_is_double)
		return true;
	if (perpendicular_runs_through)
		return arm_weight != BOX_DOUBLE && opposite_weight;
	if (arm_weight != BOX_DOUBLE)
		return true;
	return high_stroke != (perpendicular_high_weight != BOX_NONE);
}

static void draw_double_arm(struct kmscon_glyph *glyph, bool horizontal, bool on_high_side,
			    unsigned int arm_weight, unsigned int opposite_weight,
			    unsigned int perpendicular_low_weight,
			    unsigned int perpendicular_high_weight)
{
	unsigned int cell_width = glyph->buf.width;
	unsigned int cell_height = glyph->buf.height;
	unsigned int along_size = horizontal ? cell_width : cell_height;
	unsigned int across_size = horizontal ? cell_height : cell_width;
	unsigned int light_thickness = box_light_thickness(cell_width);
	unsigned int perpendicular_weight = perpendicular_low_weight > perpendicular_high_weight
						    ? perpendicular_low_weight
						    : perpendicular_high_weight;
	struct box_cross_section arm_section =
		box_cross_section_for(across_size, light_thickness, arm_weight);
	struct box_cross_section perpendicular_section =
		box_cross_section_for(along_size, light_thickness, perpendicular_weight);
	unsigned int stroke_count = arm_weight == BOX_DOUBLE ? 2 : 1;
	unsigned int stroke_index, across_start, across_end, along_start, along_end;
	bool reaches_far;

	if (!arm_weight)
		return;
	for (stroke_index = 0; stroke_index < stroke_count; stroke_index++) {
		across_start =
			stroke_index ? arm_section.high_stroke_start : arm_section.low_stroke_start;
		across_end =
			stroke_index ? arm_section.high_stroke_end : arm_section.low_stroke_end;
		reaches_far = double_arm_stroke_reaches_far(
			arm_weight, opposite_weight, perpendicular_low_weight,
			perpendicular_high_weight, stroke_index);
		if (on_high_side) {
			along_start = reaches_far ? perpendicular_section.low_stroke_start
						  : perpendicular_section.high_stroke_start;
			along_end = along_size;
		} else {
			along_start = 0;
			along_end = reaches_far ? perpendicular_section.high_stroke_end
						: perpendicular_section.low_stroke_end;
		}
		if (horizontal)
			fill(glyph, along_start, across_start, along_end, across_end, 0xff);
		else
			fill(glyph, across_start, along_start, across_end, along_end, 0xff);
	}
}

static bool box_arms_have_double(uint8_t arms)
{
	return box_arm_weight(arms, BOX_ARM_UP) == BOX_DOUBLE ||
	       box_arm_weight(arms, BOX_ARM_RIGHT) == BOX_DOUBLE ||
	       box_arm_weight(arms, BOX_ARM_DOWN) == BOX_DOUBLE ||
	       box_arm_weight(arms, BOX_ARM_LEFT) == BOX_DOUBLE;
}

static void draw_box_lines_with_doubles(struct kmscon_glyph *glyph, uint8_t arms)
{
	unsigned int up = box_arm_weight(arms, BOX_ARM_UP);
	unsigned int right = box_arm_weight(arms, BOX_ARM_RIGHT);
	unsigned int down = box_arm_weight(arms, BOX_ARM_DOWN);
	unsigned int left = box_arm_weight(arms, BOX_ARM_LEFT);

	draw_double_arm(glyph, false, false, up, down, left, right);
	draw_double_arm(glyph, false, true, down, up, left, right);
	draw_double_arm(glyph, true, false, left, right, up, down);
	draw_double_arm(glyph, true, true, right, left, up, down);
}

static void draw_box_dashes(struct kmscon_glyph *glyph, uint32_t ch)
{
	unsigned int cell_width = glyph->buf.width;
	unsigned int cell_height = glyph->buf.height;
	unsigned int pattern_index = ch >= 0x254c ? ch - 0x254c : ch - 0x2504;
	unsigned int dash_count = ch >= 0x254c ? 2 : pattern_index < 4 ? 3 : 4;
	bool vertical = pattern_index & 0x2;
	unsigned int weight = pattern_index & 0x1 ? BOX_HEAVY : BOX_LIGHT;
	unsigned int thickness = box_stroke_thickness(cell_width, weight);
	unsigned int dash_length_axis = vertical ? cell_height : cell_width;
	unsigned int stroke_start =
		box_stroke_start(vertical ? cell_width : cell_height, thickness);
	unsigned int dash_index, dash_start, dash_end;

	for (dash_index = 0; dash_index < dash_count; dash_index++) {
		dash_start = ((4 * dash_index + 1) * dash_length_axis + 2 * dash_count) /
			     (4 * dash_count);
		dash_end = ((4 * dash_index + 3) * dash_length_axis + 2 * dash_count) /
			   (4 * dash_count);
		if (dash_end <= dash_start)
			dash_end = dash_start + 1;
		if (vertical)
			fill(glyph, stroke_start, dash_start, stroke_start + thickness, dash_end,
			     0xff);
		else
			fill(glyph, dash_start, stroke_start, dash_end, stroke_start + thickness,
			     0xff);
	}
}

static bool within_half_thickness(double offset, double half_thickness)
{
	return offset >= -half_thickness && offset <= half_thickness;
}

typedef bool (*sample_coverage_check)(double sample_x, double sample_y, const void *shape_geometry);

static void rasterise_supersampled_coverage(struct kmscon_glyph *glyph,
					    sample_coverage_check sample_is_covered,
					    const void *shape_geometry)
{
	unsigned int cell_width = glyph->buf.width;
	unsigned int cell_height = glyph->buf.height;
	unsigned int pixel_x, pixel_y, sample_column, sample_row, covered_samples;

	for (pixel_y = 0; pixel_y < cell_height; pixel_y++) {
		for (pixel_x = 0; pixel_x < cell_width; pixel_x++) {
			covered_samples = 0;
			for (sample_row = 0; sample_row < COVERAGE_SUPERSAMPLING; sample_row++)
				for (sample_column = 0; sample_column < COVERAGE_SUPERSAMPLING;
				     sample_column++)
					covered_samples += sample_is_covered(
						pixel_x + (sample_column + 0.5) /
								  COVERAGE_SUPERSAMPLING,
						pixel_y +
							(sample_row + 0.5) / COVERAGE_SUPERSAMPLING,
						shape_geometry);
			if (covered_samples)
				glyph->buf.data[pixel_y * cell_width + pixel_x] =
					covered_samples * 0xff /
					(COVERAGE_SUPERSAMPLING * COVERAGE_SUPERSAMPLING);
		}
	}
}

struct box_arc_geometry {
	double stroke_center_x;
	double stroke_center_y;
	double circle_x;
	double circle_y;
	double radius;
	double half_thickness;
	int toward_right;
	int toward_down;
};

static bool arc_sample_covered(double sample_x, double sample_y, const void *shape_geometry)
{
	const struct box_arc_geometry *arc = shape_geometry;
	bool beyond_circle_horizontally = (sample_x - arc->circle_x) * arc->toward_right >= 0;
	bool beyond_circle_vertically = (sample_y - arc->circle_y) * arc->toward_down >= 0;
	double inner_radius, outer_radius, distance_squared;

	if (beyond_circle_horizontally && !beyond_circle_vertically)
		return within_half_thickness(sample_y - arc->stroke_center_y, arc->half_thickness);
	if (beyond_circle_vertically && !beyond_circle_horizontally)
		return within_half_thickness(sample_x - arc->stroke_center_x, arc->half_thickness);
	if (beyond_circle_horizontally && beyond_circle_vertically)
		return false;
	inner_radius = arc->radius > arc->half_thickness ? arc->radius - arc->half_thickness : 0;
	outer_radius = arc->radius + arc->half_thickness;
	distance_squared = (sample_x - arc->circle_x) * (sample_x - arc->circle_x) +
			   (sample_y - arc->circle_y) * (sample_y - arc->circle_y);
	return distance_squared >= inner_radius * inner_radius &&
	       distance_squared <= outer_radius * outer_radius;
}

static void draw_box_arc(struct kmscon_glyph *glyph, uint32_t ch)
{
	unsigned int cell_width = glyph->buf.width;
	unsigned int cell_height = glyph->buf.height;
	unsigned int thickness = box_light_thickness(cell_width);
	struct box_arc_geometry arc;
	double room_horizontally, room_vertically;

	arc.half_thickness = thickness / 2.0;
	arc.stroke_center_x = box_stroke_start(cell_width, thickness) + arc.half_thickness;
	arc.stroke_center_y = box_stroke_start(cell_height, thickness) + arc.half_thickness;
	arc.toward_right = ch == 0x256d || ch == 0x2570 ? 1 : -1;
	arc.toward_down = ch == 0x256d || ch == 0x256e ? 1 : -1;
	room_horizontally =
		arc.toward_right > 0 ? cell_width - arc.stroke_center_x : arc.stroke_center_x;
	room_vertically =
		arc.toward_down > 0 ? cell_height - arc.stroke_center_y : arc.stroke_center_y;
	arc.radius = room_horizontally < room_vertically ? room_horizontally : room_vertically;
	arc.circle_x = arc.stroke_center_x + arc.toward_right * arc.radius;
	arc.circle_y = arc.stroke_center_y + arc.toward_down * arc.radius;
	rasterise_supersampled_coverage(glyph, arc_sample_covered, &arc);
}

struct box_diagonal_geometry {
	double cell_width;
	double cell_height;
	double half_thickness;
	bool rising;
	bool falling;
};

static bool diagonal_sample_covered(double sample_x, double sample_y, const void *shape_geometry)
{
	const struct box_diagonal_geometry *diagonal = shape_geometry;
	double length_squared = diagonal->cell_width * diagonal->cell_width +
				diagonal->cell_height * diagonal->cell_height;
	double reach_squared = diagonal->half_thickness * diagonal->half_thickness * length_squared;
	double rising_offset = diagonal->cell_height * sample_x + diagonal->cell_width * sample_y -
			       diagonal->cell_width * diagonal->cell_height;
	double falling_offset = diagonal->cell_height * sample_x - diagonal->cell_width * sample_y;

	return (diagonal->rising && rising_offset * rising_offset <= reach_squared) ||
	       (diagonal->falling && falling_offset * falling_offset <= reach_squared);
}

static void draw_box_diagonal(struct kmscon_glyph *glyph, uint32_t ch)
{
	struct box_diagonal_geometry diagonal = {
		.cell_width = glyph->buf.width,
		.cell_height = glyph->buf.height,
		.half_thickness = box_light_thickness(glyph->buf.width) / 2.0,
		.rising = ch != 0x2572,
		.falling = ch != 0x2571,
	};

	rasterise_supersampled_coverage(glyph, diagonal_sample_covered, &diagonal);
}

static void draw_box_symbol(struct kmscon_glyph *glyph, uint32_t ch)
{
	uint8_t arms = box_arms[ch - BOX_FIRST];

	if (ch >= ARC_FIRST && ch <= ARC_LAST)
		draw_box_arc(glyph, ch);
	else if (ch >= DIAGONAL_FIRST && ch <= DIAGONAL_LAST)
		draw_box_diagonal(glyph, ch);
	else if (box_is_dashed(ch))
		draw_box_dashes(glyph, ch);
	else if (box_arms_have_double(arms))
		draw_box_lines_with_doubles(glyph, arms);
	else
		draw_box_lines(glyph, arms);
}

/**
 * kmscon_font_blocks_has_glyph:
 * @ch: Symbol to check
 *
 * Returns: true if @ch is a Block Element or Box Drawing symbol, drawn by
 * kmscon_font_blocks_render()
 */
bool kmscon_font_blocks_has_glyph(uint32_t ch)
{
	return (ch >= BLOCKS_FIRST && ch <= BLOCKS_LAST) || box_has_glyph(ch);
}

/**
 * kmscon_font_blocks_render:
 * @font: Font object, used for the cell size
 * @ch: Block Element or Box Drawing symbol to draw
 *
 * Draws @ch, with the cell size of @font.
 *
 * Returns: a new allocated glyph object on success, NULL on failure
 */
struct kmscon_glyph *kmscon_font_blocks_render(struct kmscon_font *font, uint32_t ch)
{
	struct kmscon_glyph *glyph;
	unsigned int w = font->width;
	unsigned int h = font->height;

	if (!kmscon_font_blocks_has_glyph(ch) || !w || !h)
		return NULL;

	glyph = calloc(1, sizeof(*glyph) + w * h);
	if (!glyph)
		return NULL;

	glyph->double_width = false;
	glyph->buf.width = w;
	glyph->buf.height = h;

	if (box_has_glyph(ch)) {
		draw_box_symbol(glyph, ch);
		return glyph;
	}

	switch (ch) {
	case 0x2580: // ▀ Upper Half Block
		fill(glyph, 0, 0, w, h / 2, 0xff);
		break;
	case 0x2581 ... 0x2588: // ▁ to █ Lower One Eighth Block to Full Block
		fill(glyph, 0, h - eighths(h, ch - 0x2580), w, h, 0xff);
		break;
	case 0x2589 ... 0x258f: // ▉ to ▏ Left Seven Eighths Block to Left One Eighth Block
		fill(glyph, 0, 0, eighths(w, 0x2590 - ch), h, 0xff);
		break;
	case 0x2590: // ▐ Right Half Block
		fill(glyph, w / 2, 0, w, h, 0xff);
		break;
	case 0x2591: // ░ Light Shade
		fill(glyph, 0, 0, w, h, 0x40);
		break;
	case 0x2592: // ▒ Medium Shade
		fill(glyph, 0, 0, w, h, 0x80);
		break;
	case 0x2593: // ▓ Dark Shade
		fill(glyph, 0, 0, w, h, 0xc0);
		break;
	case 0x2594: // ▔ Upper One Eighth Block
		fill(glyph, 0, 0, w, eighths(h, 1), 0xff);
		break;
	case 0x2595: // ▕ Right One Eighth Block
		fill(glyph, w - eighths(w, 1), 0, w, h, 0xff);
		break;
	default: // ▖ to ▟ Quadrants
		draw_quadrants(glyph, quadrants[ch - 0x2596]);
		break;
	}
	return glyph;
}
