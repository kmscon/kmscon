/*
 * Kmscon - DRM2D Video backend
 *
 * Copyright (c) 2011-2013 David Herrmann <dh.herrmann@googlemail.com>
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

/* Internal definitions */

#ifndef DRM2D_INTERNAL_H
#define DRM2D_INTERNAL_H

#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>
#include "drm_shared_internal.h"
#include "video.h"

struct drm2d_rb {
	uint32_t id;
	uint32_t handle;
	uint32_t stride;
	uint64_t size;
	void *map;
};

struct drm2d_display {
	struct drm_display ddrm;
	int current_rb;
	struct drm2d_rb rb[2];
};

int drm2d_display_blend(struct display *disp, const struct video_blend_req *req);
int drm2d_display_blit(struct display *disp, const uint32_t *pixels, unsigned int width,
		       unsigned int height, int32_t x, int32_t y);
int drm2d_display_clear(struct display *disp, uint8_t r, uint8_t g, uint8_t b);

#endif /* DRM2D_INTERNAL_H */
