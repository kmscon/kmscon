#include <assert.h>
#include <stdlib.h>

#include "../src/font/blocks.c"

static const unsigned int cell_sizes[][2] = {{8, 16}, {9, 18}, {12, 25}, {13, 27}, {16, 33}};

static struct kmscon_glyph *render_symbol(unsigned int cell_width, unsigned int cell_height,
					  uint32_t symbol)
{
	struct kmscon_font sized_font = {.width = cell_width, .height = cell_height};
	struct kmscon_glyph *glyph = kmscon_font_blocks_render(&sized_font, symbol);

	assert(glyph);
	assert(glyph->buf.width == cell_width && glyph->buf.height == cell_height);
	return glyph;
}

static uint8_t pixel_at(const struct kmscon_glyph *glyph, unsigned int column, unsigned int row)
{
	return glyph->buf.data[row * glyph->buf.width + column];
}

static void assert_same_row(const struct kmscon_glyph *upper_glyph, unsigned int upper_row,
			    const struct kmscon_glyph *lower_glyph, unsigned int lower_row)
{
	unsigned int column;

	for (column = 0; column < upper_glyph->buf.width; column++)
		assert(pixel_at(upper_glyph, column, upper_row) ==
		       pixel_at(lower_glyph, column, lower_row));
}

static void assert_same_column(const struct kmscon_glyph *left_glyph, unsigned int left_column,
			       const struct kmscon_glyph *right_glyph, unsigned int right_column)
{
	unsigned int row;

	for (row = 0; row < left_glyph->buf.height; row++)
		assert(pixel_at(left_glyph, left_column, row) ==
		       pixel_at(right_glyph, right_column, row));
}

static bool row_has_ink(const struct kmscon_glyph *glyph, unsigned int row)
{
	unsigned int column;

	for (column = 0; column < glyph->buf.width; column++)
		if (pixel_at(glyph, column, row))
			return true;
	return false;
}

static void test_coverage_of_box_drawing(void)
{
	assert(kmscon_font_blocks_has_glyph(0x2502));
	assert(kmscon_font_blocks_has_glyph(0x2523));
	assert(kmscon_font_blocks_has_glyph(0x2570));
	assert(kmscon_font_blocks_has_glyph(0x257f));
	assert(kmscon_font_blocks_has_glyph(0x2588));
	assert(kmscon_font_blocks_has_glyph(0x2504));
	assert(kmscon_font_blocks_has_glyph(0x250b));
	assert(kmscon_font_blocks_has_glyph(0x254f));
	assert(!kmscon_font_blocks_has_glyph(0x2550));
	assert(!kmscon_font_blocks_has_glyph(0x2571));
	assert(!kmscon_font_blocks_has_glyph(0x24ff));
}

static void test_vertical_lines_join_between_rows(void)
{
	static const uint32_t light_vertical[] = {0x2502, 0x251c, 0x2524, 0x253c};
	static const uint32_t heavy_vertical[] = {0x2503, 0x2523, 0x252b, 0x254b};
	unsigned int size_index, symbol_index;

	for (size_index = 0; size_index < sizeof(cell_sizes) / sizeof(cell_sizes[0]);
	     size_index++) {
		unsigned int cell_width = cell_sizes[size_index][0];
		unsigned int cell_height = cell_sizes[size_index][1];
		struct kmscon_glyph *light_trunk = render_symbol(cell_width, cell_height, 0x2502);
		struct kmscon_glyph *heavy_trunk = render_symbol(cell_width, cell_height, 0x2503);
		struct kmscon_glyph *light_corner = render_symbol(cell_width, cell_height, 0x2514);
		struct kmscon_glyph *heavy_corner = render_symbol(cell_width, cell_height, 0x2517);
		struct kmscon_glyph *rounded_corner =
			render_symbol(cell_width, cell_height, 0x2570);

		assert(row_has_ink(light_trunk, 0) && row_has_ink(light_trunk, cell_height - 1));
		for (symbol_index = 0; symbol_index < 4; symbol_index++) {
			struct kmscon_glyph *light_tee = render_symbol(
				cell_width, cell_height, light_vertical[symbol_index]);
			struct kmscon_glyph *heavy_tee = render_symbol(
				cell_width, cell_height, heavy_vertical[symbol_index]);

			assert_same_row(light_trunk, cell_height - 1, light_tee, 0);
			assert_same_row(light_tee, cell_height - 1, light_trunk, 0);
			assert_same_row(heavy_trunk, cell_height - 1, heavy_tee, 0);
			assert_same_row(heavy_tee, cell_height - 1, heavy_trunk, 0);
			free(light_tee);
			free(heavy_tee);
		}
		assert_same_row(light_trunk, cell_height - 1, light_corner, 0);
		assert_same_row(heavy_trunk, cell_height - 1, heavy_corner, 0);
		assert_same_row(light_trunk, cell_height - 1, rounded_corner, 0);
		free(light_trunk);
		free(heavy_trunk);
		free(light_corner);
		free(heavy_corner);
		free(rounded_corner);
	}
}

static void test_horizontal_lines_join_between_columns(void)
{
	unsigned int size_index;

	for (size_index = 0; size_index < sizeof(cell_sizes) / sizeof(cell_sizes[0]);
	     size_index++) {
		unsigned int cell_width = cell_sizes[size_index][0];
		unsigned int cell_height = cell_sizes[size_index][1];
		struct kmscon_glyph *light_line = render_symbol(cell_width, cell_height, 0x2500);
		struct kmscon_glyph *heavy_line = render_symbol(cell_width, cell_height, 0x2501);
		struct kmscon_glyph *light_tee = render_symbol(cell_width, cell_height, 0x251c);
		struct kmscon_glyph *heavy_tee = render_symbol(cell_width, cell_height, 0x2523);
		struct kmscon_glyph *rounded_corner =
			render_symbol(cell_width, cell_height, 0x2570);

		assert_same_column(light_tee, cell_width - 1, light_line, 0);
		assert_same_column(heavy_tee, cell_width - 1, heavy_line, 0);
		assert_same_column(rounded_corner, cell_width - 1, light_line, 0);
		assert_same_column(light_line, cell_width - 1, light_line, 0);
		free(light_line);
		free(heavy_line);
		free(light_tee);
		free(heavy_tee);
		free(rounded_corner);
	}
}

static bool column_has_ink(const struct kmscon_glyph *glyph, unsigned int column)
{
	unsigned int row;

	for (row = 0; row < glyph->buf.height; row++)
		if (pixel_at(glyph, column, row))
			return true;
	return false;
}

static unsigned int count_ink_runs(const struct kmscon_glyph *glyph, bool vertical,
				   unsigned int *longest_gap, unsigned int *shortest_gap)
{
	unsigned int length = vertical ? glyph->buf.height : glyph->buf.width;
	unsigned int position, runs = 0, gap = 0, leading_gap = 0;
	bool previous_ink = false, seen_ink = false;

	*longest_gap = 0;
	*shortest_gap = length;
	for (position = 0; position < length; position++) {
		bool ink =
			vertical ? row_has_ink(glyph, position) : column_has_ink(glyph, position);

		if (ink && !previous_ink) {
			runs++;
			if (seen_ink) {
				if (gap > *longest_gap)
					*longest_gap = gap;
				if (gap < *shortest_gap)
					*shortest_gap = gap;
			} else {
				leading_gap = gap;
			}
			seen_ink = true;
			gap = 0;
		}
		if (!ink)
			gap++;
		previous_ink = ink;
	}
	gap += leading_gap;
	if (gap > *longest_gap)
		*longest_gap = gap;
	if (gap < *shortest_gap)
		*shortest_gap = gap;
	return runs;
}

static void test_dashes_tile_evenly_and_align_with_lines(void)
{
	static const struct {
		uint32_t dashed_symbol;
		uint32_t solid_symbol;
		bool vertical;
		unsigned int dash_count;
	} dash_patterns[] = {
		{0x2504, 0x2500, false, 3}, {0x2505, 0x2501, false, 3}, {0x2506, 0x2502, true, 3},
		{0x2507, 0x2503, true, 3},  {0x2508, 0x2500, false, 4}, {0x2509, 0x2501, false, 4},
		{0x250a, 0x2502, true, 4},  {0x250b, 0x2503, true, 4},	{0x254c, 0x2500, false, 2},
		{0x254d, 0x2501, false, 2}, {0x254e, 0x2502, true, 2},	{0x254f, 0x2503, true, 2},
	};
	unsigned int size_index, pattern_index, position, longest_gap, shortest_gap;

	for (size_index = 0; size_index < sizeof(cell_sizes) / sizeof(cell_sizes[0]);
	     size_index++) {
		unsigned int cell_width = cell_sizes[size_index][0];
		unsigned int cell_height = cell_sizes[size_index][1];

		for (pattern_index = 0;
		     pattern_index < sizeof(dash_patterns) / sizeof(dash_patterns[0]);
		     pattern_index++) {
			struct kmscon_glyph *dashed =
				render_symbol(cell_width, cell_height,
					      dash_patterns[pattern_index].dashed_symbol);
			struct kmscon_glyph *solid = render_symbol(
				cell_width, cell_height, dash_patterns[pattern_index].solid_symbol);
			bool vertical = dash_patterns[pattern_index].vertical;

			assert(count_ink_runs(dashed, vertical, &longest_gap, &shortest_gap) ==
			       dash_patterns[pattern_index].dash_count);
			assert(longest_gap - shortest_gap <= 1);
			for (position = 0; position < (vertical ? cell_height : cell_width);
			     position++) {
				if (vertical && row_has_ink(dashed, position))
					assert_same_row(dashed, position, solid, position);
				if (!vertical && column_has_ink(dashed, position))
					assert_same_column(dashed, position, solid, position);
			}
			free(dashed);
			free(solid);
		}
	}
}

int main(void)
{
	test_coverage_of_box_drawing();
	test_vertical_lines_join_between_rows();
	test_horizontal_lines_join_between_columns();
	test_dashes_tile_evenly_and_align_with_lines();
	return 0;
}
