/*
 * kmscon - Render
 *
 * Copyright (c) 2012 David Herrmann <dh.herrmann@googlemail.com>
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
 * SECTION:render
 * @short_description: Render
 * @include: render_internal.h
 *
 * TODO
 */

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include "font/font.h"
#include "render_internal.h"
#include "shl/log.h"
#include "shl/misc.h"
#include "shl/register.h"
#include "video/video.h"

#define LOG_SUBSYSTEM "render"

static struct shl_register render_reg = SHL_REGISTER_INIT(render_reg);

static void update_pointer(struct render *rdr);

static inline void render_destroy(void *data)
{
	const struct render_ops *ops = data;

	shl_module_unref(ops->owner);
}

/**
 * render_register:
 * @ops: Render operations and name for new backend
 *
 * This register a new render backend with operations set to @ops. The name
 * @ops->name must be valid.
 *
 * The first font that is registered automatically becomes the default and
 * fallback. So make sure you register a safe fallback as first backend.
 * If this is unregistered, the next in the list becomes the default
 * and fallback.
 *
 * Returns: 0 on success, negative error code on failure
 */
SHL_EXPORT
int render_register(const struct render_ops *ops)
{
	int ret;

	if (!ops)
		return -EINVAL;

	log_debug("register render backend %s", ops->name);

	ret = shl_register_add_cb(&render_reg, ops->name, (void *)ops, render_destroy);
	if (ret) {
		log_error("cannot register render backend %s: %d", ops->name, ret);
		return ret;
	}

	shl_module_ref(ops->owner);
	return 0;
}

/**
 * render_unregister:
 * @ops: Operations of the backend
 *
 * This unregisters the render-backend registered with @ops. If it is not
 * registered, nothing is done.
 */
SHL_EXPORT
void render_unregister(const struct render_ops *ops)
{
	if (!ops)
		return;

	log_debug("unregister backend %s", ops->name);
	shl_register_remove(&render_reg, ops->name);
}

static int new_render(struct render *render, const char *backend)
{
	struct shl_register_record *record;
	const char *name = backend ? backend : "<default>";

	render->ref = 1;

	if (backend)
		record = shl_register_find(&render_reg, backend);
	else
		record = shl_register_first(&render_reg);

	if (!record) {
		log_error("requested backend '%s' not found", name);
		return -ENOENT;
	}

	render->record = record;
	render->ops = record->data;

	if (render->ops->init) {
		int ret;

		ret = render->ops->init(render);
		if (ret) {
			log_warning("backend %s cannot create renderer %d", name, ret);
			shl_register_record_unref(record);
			return ret;
		}
	}
	return 0;
}

/**
 * render_new:
 * @out: A pointer to the new render is stored here
 * @backend: Backend to use or NULL for default backend
 * @orientation: Orientation to use for output
 * @disp: Display to render to
 * @hw_cursor: Use the HW cursor of the display for the pointer
 *
 * If @hw_cursor is true, the HW cursor is created when a font is set with
 * render_set(). If the display has no HW cursor, the render falls back to
 * drawing the pointer in software with render_draw_pointer().
 *
 * Returns: 0 on success, error code on failure
 */
int render_new(struct render **out, const char *backend, enum Orientation orientation,
	       struct display *disp, bool hw_cursor)
{
	struct render *text;
	int ret;

	if (!out || !disp)
		return -EINVAL;

	text = calloc(1, sizeof(*text));
	if (!text) {
		log_error("cannot allocate memory for new text-renderer");
		return -ENOMEM;
	}

	text->orientation = orientation;
	text->hw_cursor = hw_cursor;

	ret = new_render(text, backend);
	if (ret) {
		if (backend)
			ret = new_render(text, NULL);
		if (ret)
			goto err_free;
	}
	text->disp = disp;
	display_ref(disp);

	log_debug("using: be: %s", text->ops->name);
	*out = text;
	return 0;

err_free:
	free(text);
	return ret;
}

/**
 * render_ref:
 * @text: Valid render object
 *
 * This increases the reference count of @text by one.
 */
void render_ref(struct render *text)
{
	if (!text || !text->ref)
		return;

	++text->ref;
}

/**
 * render_unref:
 * @text: Valid render object
 *
 * This decreases the reference count of @text by one. If it drops to zero, the
 * object is freed.
 */
void render_unref(struct render *text)
{
	if (!text || !text->ref || --text->ref)
		return;

	log_debug("freeing render");
	render_unset(text);
	display_unref(text->disp);

	if (text->ops->destroy)
		text->ops->destroy(text);
	shl_register_record_unref(text->record);
	free(text);
}

/**
 * render_set:
 * @rdr: Valid render object
 * @font: font object
 *
 * This makes the render @rdr use the font @font. You
 * can drop your reference to the font after calling this.
 * This calls render_unset() first to remove all previous associations.
 * The HW cursor, if in use, is re-generated to match the new font size.
 * None of the arguments can be NULL!
 * If this function fails then you must assume that no font will be set
 * and the object is invalid.
 *
 * Returns: 0 on success, negative error code on failure.
 */
int render_set(struct render *rdr, struct kmscon_font *font)
{
	int ret;

	if (!rdr || !font)
		return -EINVAL;

	if (rdr->font == font)
		return 0;

	render_unset(rdr);
	rdr->font = font;

	if (rdr->ops->set) {
		ret = rdr->ops->set(rdr);
		if (ret) {
			rdr->font = NULL;
			return ret;
		}
	}
	kmscon_font_ref(rdr->font);
	update_pointer(rdr);
	return 0;
}

/**
 * render_unset():
 * @rdr: render object
 *
 * This redos render_set() by dropping the internal references to the font
 * and invalidating the object. You need to call render_set()
 * again to make use of this render.
 * This is automatically called when the render is destroyed.
 */
void render_unset(struct render *rdr)
{
	if (!rdr || !rdr->font)
		return;

	if (rdr->ops->unset)
		rdr->ops->unset(rdr);

	kmscon_font_unref(rdr->font);
	rdr->font = NULL;
	free(rdr->pointer);
	rdr->pointer = NULL;
	rdr->cols = 0;
	rdr->rows = 0;
	rdr->rendering = false;
}

/**
 * render_resize:
 * @rdr: valid render object
 * @cols: number of columns
 * @rows: number of rows
 *
 * After setting the arguments with render_set(), the renderer will compute
 * the number of columns/rows of the console that it can display on the screen.
 * But in case of multi-screen setup the actual size of the terminal might be
 * smaller, so call this function to set the current terminal size.
 */
void render_resize(struct render *rdr, unsigned int cols, unsigned int rows)
{
	if (!rdr || !cols || cols > rdr->max_cols || !rows || rows > rdr->max_rows)
		return;
	if (rdr->ops->resize)
		rdr->ops->resize(rdr, cols, rows);
}

unsigned int render_get_width(struct render *rdr)
{
	if (!rdr)
		return 0;
	if (rdr->orientation == OR_NORMAL || rdr->orientation == OR_UPSIDE_DOWN)
		return display_get_width(rdr->disp);
	else
		return display_get_height(rdr->disp);
}

unsigned int render_get_height(struct render *rdr)
{
	if (!rdr)
		return 0;
	if (rdr->orientation == OR_NORMAL || rdr->orientation == OR_UPSIDE_DOWN)
		return display_get_height(rdr->disp);
	else
		return display_get_width(rdr->disp);
}

unsigned int render_get_cols(struct render *rdr, unsigned int font_width)
{
	if (!rdr || !font_width)
		return 0;

	return render_get_width(rdr) / font_width;
}

unsigned int render_get_rows(struct render *rdr, unsigned int font_height)
{
	if (!rdr || !font_height)
		return 0;

	return render_get_height(rdr) / font_height;
}

/**
 * render_get_orientation:
 * @rdr: valid render object
 *
 * With a valid @rdr passed it, this returns the currently active orientation
 * of the output/screen. Possible values are:
 *
 *   - OR_NORMAL
 *   - OR_RIGHT
 *   - OR_UPSIDE_DOWN
 *   - OR_LEFT
 *
 * Returns: Current orientation enum or OR_NORMAL if @rdr is invalid
 */
enum Orientation render_get_orientation(struct render *rdr)
{
	if (!rdr)
		return OR_NORMAL;

	return rdr->orientation;
}

/* The name of the backend */
SHL_EXPORT
const char *render_get_name(struct render *rdr)
{
	if (!rdr)
		return NULL;

	return rdr->ops->name;
}

/* The current font width */
SHL_EXPORT
unsigned int render_get_font_width(struct render *rdr)
{
	if (!rdr || !rdr->font)
		return 0;

	return rdr->font->width;
}

/* The current font height */
SHL_EXPORT
unsigned int render_get_font_height(struct render *rdr)
{
	if (!rdr || !rdr->font)
		return 0;

	return rdr->font->height;
}

/**
 * render_rotate:
 * @rdr: valid render object
 * @orientation: enum value representing the desired output-orientation
 *
 * Update the rotation/orientation of the render. It can be one of:
 *
 *   - OR_NORMAL
 *   - OR_RIGHT
 *   - OR_UPSIDE_DOWN
 *   - OR_LEFT
 *
 * The HW cursor, if in use, is re-generated to match the new orientation.
 *
 * Returns: 0 on success, negative error code on failure.
 */
int render_rotate(struct render *rdr, enum Orientation orientation)
{
	int ret = 0;

	if (rdr->ops->rotate)
		ret = rdr->ops->rotate(rdr, orientation);
	if (!ret)
		update_pointer(rdr);
	return ret;
}

/**
 * render_prepare:
 * @rdr: valid render object
 * @attr: glyph attributes
 *
 * This starts a rendering-round. When rendering a console via a render,
 * you have to call this first, then render all your glyphs via
 * render_draw() and finally use render_render(). If you modify this
 * render during rendering or if you activate different OpenGL contexts in
 * between, you need to restart rendering by calling render_prepare() again
 * and redoing everything from the beginning.
 *
 * Returns: 0 on success, negative error code on failure.
 */
int render_prepare(struct render *rdr, struct tsm_attr *attr, bool blinking)
{
	int ret = 0;

	if (!rdr || !rdr->font || !rdr->disp)
		return -EINVAL;

	rdr->rendering = true;
	rdr->blinking = blinking;
	rdr->pointer_visible = false;
	if (rdr->ops->prepare)
		ret = rdr->ops->prepare(rdr, attr);
	if (ret)
		rdr->rendering = false;

	return ret;
}

static bool is_cursor_blinking(enum tsm_cursor_style style)
{
	return (!style || style & 1);
}

static bool is_underline(enum tsm_cursor_style style)
{
	return (style == TSM_CURSOR_UNDERLINE_BLINK || style == TSM_CURSOR_UNDERLINE_STEADY);
}

static bool is_block(enum tsm_cursor_style style)
{
	return (style == TSM_CURSOR_DEFAULT || style == TSM_CURSOR_BLOCK_BLINK ||
		style == TSM_CURSOR_BLOCK_STEADY);
}

static bool is_vbar(enum tsm_cursor_style style)
{
	return (style == TSM_CURSOR_VBAR_BLINK || style == TSM_CURSOR_VBAR_STEADY);
}

/**
 * render_draw:
 * @rdr: valid render object
 * @vte: valid tsm vte
 *
 * This draw all cells in the screen.
 *
 * Returns: 0 on success or negative error code if this glyph couldn't be drawn.
 */
int render_draw(struct render *rdr, struct tsm_vte *vte, bool cursor_blink)
{
	const struct tsm_cell *cells;
	struct render_cursor cursor = {0};
	enum tsm_cursor_style style;
	bool visible;

	if (!rdr || !rdr->rendering || !vte)
		return -EINVAL;

	cells = tsm_vte_render(vte);
	if (!cells)
		return -ENOMEM;
	visible = tsm_vte_get_cursor(vte, &cursor.x, &cursor.y);
	style = tsm_vte_get_cursor_style(vte);

	if (cursor.x < rdr->cols && cursor.y < rdr->rows) {
		unsigned offset = cursor.x + cursor.y * rdr->cols;

		cursor.visible = visible;
		cursor.cell.fg = cells[offset].fg;
		cursor.cell.bg = cells[offset].bg;
		if (is_cursor_blinking(style))
			cursor.visible = cursor.visible && !cursor_blink;
		if (is_underline(style)) {
			cursor.cell.attr =
				(cells[offset].attr & TSM_ATTR_UNDERLINE) ^ TSM_ATTR_UNDERLINE;
			cursor.cell.ch = cells[offset].ch;
		} else if (is_block(style)) {
			cursor.cell.fg = cells[offset].bg;
			cursor.cell.bg = cells[offset].fg;
			cursor.cell.ch = cells[offset].ch;
		} else if (is_vbar(style))
			cursor.cell.ch = FONT_VBAR;
	}
	return rdr->ops->draw(rdr, cells, &cursor);
}

/*
 * The pointer position is relative to the terminal font @font, but the render
 * may use a different font size on a scaled screen: convert the position to
 * the font of the render.
 */
static void scale_pointer(struct render *rdr, struct kmscon_font *font, int32_t *x, int32_t *y)
{
	if (!font || !font->width || !font->height)
		return;

	*x = *x * (int32_t)FONT_WIDTH(rdr) / (int32_t)font->width;
	*y = *y * (int32_t)FONT_HEIGHT(rdr) / (int32_t)font->height;
}

/*
 * Half the size of the pointer image, in pixels of the text area, rounded up
 * with one more pixel, so the image is always within @half of its center, in
 * any orientation.
 */
static void pointer_half_size(struct render *rdr, int32_t *half_w, int32_t *half_h)
{
	bool rotate = rdr->orientation == OR_LEFT || rdr->orientation == OR_RIGHT;
	int32_t w = rotate ? rdr->pointer_h : rdr->pointer_w;
	int32_t h = rotate ? rdr->pointer_w : rdr->pointer_h;

	*half_w = (w + 1) / 2 + 1;
	*half_h = (h + 1) / 2 + 1;
}

/*
 * Clamp the pointer position (@x, @y), in pixels of the text area, so the
 * pointer image stays in the text area. bbulk only redraws the text area, so
 * a software pointer over the margins would never be erased.
 */
static void clamp_pointer(struct render *rdr, int32_t *x, int32_t *y)
{
	int32_t sw = rdr->cols * FONT_WIDTH(rdr);
	int32_t sh = rdr->rows * FONT_HEIGHT(rdr);
	int32_t half_w, half_h;

	pointer_half_size(rdr, &half_w, &half_h);
	*x = max(min(*x, sw - half_w), half_w);
	*y = max(min(*y, sh - half_h), half_h);
}

/*
 * Convert the pointer position (@x, @y), in pixels of the text area, to the
 * position on the display, rotated like the render. The text area is centered
 * on the display.
 */
static void pointer_position(struct render *rdr, int32_t x, int32_t y, int32_t *px, int32_t *py)
{
	int32_t sw = rdr->cols * FONT_WIDTH(rdr);
	int32_t sh = rdr->rows * FONT_HEIGHT(rdr);
	int32_t dw = display_get_width(rdr->disp);
	int32_t dh = display_get_height(rdr->disp);

	switch (rdr->orientation) {
	default:
	case OR_NORMAL:
		*px = (dw - sw) / 2 + x;
		*py = (dh - sh) / 2 + y;
		break;
	case OR_UPSIDE_DOWN:
		*px = (dw - sw) / 2 + sw - x;
		*py = (dh - sh) / 2 + sh - y;
		break;
	case OR_RIGHT:
		*px = (dw - sh) / 2 + sh - y;
		*py = (dh - sw) / 2 + x;
		break;
	case OR_LEFT:
		*px = (dw - sh) / 2 + y;
		*py = (dh - sw) / 2 + sw - x;
		break;
	}
}

/*
 * Convert the pointer position (@x, @y), relative to @font, to the position on
 * the display (@px, @py). (@x, @y) are updated to the position in pixels of
 * the text area, clamped so the pointer image stays in it.
 */
static void pointer_to_display(struct render *rdr, struct kmscon_font *font, int32_t *x, int32_t *y,
			       int32_t *px, int32_t *py)
{
	scale_pointer(rdr, font, x, y);
	clamp_pointer(rdr, x, y);
	pointer_position(rdr, *x, *y, px, py);
}

/* Move or hide the HW cursor, the change is applied on the next commit */
static void set_hw_cursor(struct render *rdr, struct kmscon_font *font, int32_t x, int32_t y,
			  bool visible)
{
	int32_t px, py;

	if (!visible) {
		display_hide_cursor(rdr->disp);
		return;
	}

	pointer_to_display(rdr, font, &x, &y, &px, &py);
	display_show_cursor(rdr->disp, px, py);
}

/**
 * render_draw_pointer:
 * @rdr: valid render object
 * @font: font the position is relative to
 * @x: X-position of the center of the pointer in pixel
 * @y: Y-position of the center of the pointer in pixel
 * @visible: whether the pointer is visible
 *
 * If the HW cursor is in use, this moves it to the requested position, or
 * hides it. Otherwise the same I-beam image is blended over the frame by
 * render_render(). The position is a pixel position! You must precede this
 * call with render_prepare(). Use this function to feed the mouse pointer into
 * the rendering pipeline and finally call render_render().
 *
 * Returns: 0 on success or negative error code if it couldn't be drawn.
 */
int render_draw_pointer(struct render *rdr, struct kmscon_font *font, int32_t x, int32_t y,
			bool visible)
{
	int32_t px, py, half_w, half_h;

	if (!rdr || !rdr->rendering)
		return -EINVAL;

	if (rdr->hw_cursor) {
		set_hw_cursor(rdr, font, x, y, visible);
		return 0;
	}

	if (!visible || !rdr->pointer)
		return 0;

	pointer_to_display(rdr, font, &x, &y, &px, &py);
	rdr->pointer_visible = true;
	rdr->pointer_x = px - rdr->pointer_w / 2;
	rdr->pointer_y = py - rdr->pointer_h / 2;

	/* the text under the pointer must be redrawn on the next frame */
	pointer_half_size(rdr, &half_w, &half_h);
	if (rdr->ops->damage)
		rdr->ops->damage(rdr, x - half_w, y - half_h, x + half_w, y + half_h);
	return 0;
}

/**
 * render_move_cursor:
 * @rdr: valid render object
 * @font: font the position is relative to
 * @x: X-position of the center of the pointer in pixel
 * @y: Y-position of the center of the pointer in pixel
 * @visible: whether the pointer is visible
 *
 * Move or hide the HW cursor right away, without drawing a new frame.
 *
 * Returns: 0 on success, or a negative error code if the HW cursor is not in
 * use, or if the display needs a new frame to move it.
 */
int render_move_cursor(struct render *rdr, struct kmscon_font *font, int32_t x, int32_t y,
		       bool visible)
{
	if (!rdr || !rdr->hw_cursor || !rdr->font)
		return -EOPNOTSUPP;

	set_hw_cursor(rdr, font, x, y, visible);
	return display_update_cursor(rdr->disp);
}

/**
 * render_render:
 * @rdr: valid render object
 *
 * This does the final rendering round after render_prepare() has been
 * called and all glyphs were sent to the renderer via render_draw(), and
 * blends the software pointer over it.
 *
 * Returns: 0 on success, negative error on failure.
 */
int render_render(struct render *rdr)
{
	int ret = 0;

	if (!rdr || !rdr->rendering)
		return -EINVAL;

	if (rdr->ops->render)
		ret = rdr->ops->render(rdr);
	if (rdr->pointer_visible)
		display_blit(rdr->disp, rdr->pointer, rdr->pointer_w, rdr->pointer_h,
			     rdr->pointer_x, rdr->pointer_y);
	rdr->rendering = false;

	return ret;
}

static inline uint32_t argb(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
{
	return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/*
 * Thin I-beam: 1px stem, proportional top/bottom serifs, 1px outline halo.
 * The shape is built into a boolean mask, then rendered in a single pass
 * that fills white on the shape and a dark outline on any pixel adjacent
 * to it (8-connected).
 */
static uint32_t *generate_ibeam_cursor(unsigned int font_height, unsigned int *width,
				       unsigned int *height, bool rotate)
{
	unsigned int h, w;
	int i, x, y, ny, nx, thk;
	bool *shape, near;
	uint32_t white, outline;
	uint32_t *pixels;

	h = font_height > 8 ? font_height : 8;
	h = min(h, VIDEO_CURSOR_MAX_SIZE);
	thk = 1 + (h / 16);
	w = 2 * (h / 6) + 3 * thk;

	white = argb(255, 255, 255, 255);
	outline = argb(220, 0, 0, 0);

	shape = calloc(w, h * sizeof(*shape));
	if (!shape)
		return NULL;

	pixels = calloc(w, h * sizeof(*pixels));
	if (!pixels) {
		free(shape);
		return NULL;
	}

	if (rotate) {
		unsigned tmp = w;
		w = h;
		h = tmp;
		/* vertical stem */
		for (x = thk; x < w - thk; x++)
			for (i = 0; i < thk; i++)
				shape[x + ((h - thk) / 2) * w + i * w] = true;

		/* Top and bottom serifs */
		for (y = thk; y < h - thk; y++) {
			for (i = 0; i < thk; i++) {
				shape[i + thk + y * w] = true;
				shape[w - i - 1 - thk + y * w] = true;
			}
		}
	} else {
		/* vertical stem */
		for (y = thk; y < h - thk; y++)
			for (i = 0; i < thk; i++)
				shape[(w - thk) / 2 + y * w + i] = true;

		/* Top and bottom serifs */
		for (x = thk; x < w - thk; x++) {
			for (i = 0; i < thk; i++) {
				shape[w * (i + thk) + x] = true;
				shape[(h - i - 1 - thk) * w + x] = true;
			}
		}
	}

	/* White fill on the shape, dark halo on 8-connected neighbors */
	for (y = 0; y < h; y++) {
		for (x = 0; x < w; x++) {
			if (shape[y * w + x]) {
				pixels[y * w + x] = white;
				continue;
			}
			near = false;
			for (ny = y - thk; ny <= y + thk && !near; ny++) {
				for (nx = x - thk; nx <= x + thk && !near; nx++) {
					if (ny >= 0 && ny < (int)h && nx >= 0 && nx < (int)w &&
					    shape[ny * w + nx])
						near = true;
				}
			}
			if (near)
				pixels[y * w + x] = outline;
		}
	}
	free(shape);
	*width = w;
	*height = h;
	return pixels;
}

/*
 * Generate the I-beam pointer image, matching the font size and orientation of
 * the render. It is used for both the HW cursor and the software pointer.
 */
static void update_pointer(struct render *rdr)
{
	bool rotate = rdr->orientation == OR_LEFT || rdr->orientation == OR_RIGHT;

	if (!rdr->font)
		return;

	free(rdr->pointer);
	rdr->pointer =
		generate_ibeam_cursor(FONT_HEIGHT(rdr), &rdr->pointer_w, &rdr->pointer_h, rotate);
	render_refresh_cursor(rdr);
}

/**
 * render_refresh_cursor:
 * @rdr: valid render object
 *
 * Upload the pointer image as the HW cursor of the display, after a font or
 * orientation change, or if another user of the display replaced it. If the
 * display has no HW cursor, fall back to software for the lifetime of the
 * render. Does nothing if HW cursor is not in use, or if no font is set yet.
 */
void render_refresh_cursor(struct render *rdr)
{
	unsigned int w, h;

	if (!rdr || !rdr->hw_cursor || !rdr->font)
		return;

	w = rdr->pointer_w;
	h = rdr->pointer_h;
	display_destroy_cursor(rdr->disp);
	if (!rdr->pointer || display_setup_cursor(rdr->disp, rdr->pointer, w, h, w / 2, h / 2)) {
		log_debug("HW cursor not available for display %s, using software",
			  display_name(rdr->disp));
		rdr->hw_cursor = false;
	} else {
		log_debug("HW cursor enabled for display %s", display_name(rdr->disp));
	}
}

/**
 * render_destroy_cursor:
 * @rdr: valid render object
 *
 * Free the HW cursor of the display, if it is in use.
 */
void render_destroy_cursor(struct render *rdr)
{
	if (!rdr || !rdr->hw_cursor)
		return;

	display_destroy_cursor(rdr->disp);
	rdr->hw_cursor = false;
}

/**
 * render_hide_cursor:
 * @rdr: valid render object
 *
 * Hide the HW cursor of the display, if it is in use.
 */
void render_hide_cursor(struct render *rdr)
{
	if (!rdr || !rdr->hw_cursor)
		return;

	display_hide_cursor(rdr->disp);
}

/* Whether the pointer is displayed with the HW cursor */
bool render_has_hw_cursor(struct render *rdr)
{
	return rdr && rdr->hw_cursor && rdr->font;
}
