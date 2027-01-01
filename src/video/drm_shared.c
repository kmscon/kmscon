/*
 * Kmscon - DRM Shared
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

/*
 * DRM shared functions
 */

#include <errno.h>
#include <fcntl.h>
#include <libdrm/drm_fourcc.h>
#include <poll.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include "drm_shared_internal.h"
#include "shl/dlist.h"
#include "shl/log.h"
#include "shl/misc.h"
#include "shl/timer.h"
#include "video.h"
#include "video_internal.h"

#define LOG_SUBSYSTEM "drm_shared"

#define MAX_VT_TIMEOUT_RETRIES 20

static void modeset_drm_object_fini(struct drm_object *obj);
static void modeset_get_object_properties(int fd, struct drm_object *obj, uint32_t type);
static int set_drm_object_property(drmModeAtomicReq *req, struct drm_object *obj, const char *name,
				   uint64_t value);

static uint32_t get_property_id(int fd, drmModeObjectPropertiesPtr props, const char *name)
{
	drmModePropertyPtr prop;
	uint32_t id;
	int j;

	for (j = 0; j < props->count_props; j++) {
		prop = drmModeGetProperty(fd, props->props[j]);
		id = prop->prop_id;
		if (!strcmp(prop->name, name)) {
			drmModeFreeProperty(prop);
			return id;
		}
		drmModeFreeProperty(prop);
	}
	log_debug("drm property %s not found", name);
	return 0;
}

static uint64_t get_property_value(int fd, drmModeObjectPropertiesPtr props, const char *name)
{
	drmModePropertyPtr prop;
	uint64_t value;
	int j;

	for (j = 0; j < props->count_props; j++) {
		prop = drmModeGetProperty(fd, props->props[j]);
		value = props->prop_values[j];
		if (!strcmp(prop->name, name)) {
			drmModeFreeProperty(prop);
			return value;
		}
		drmModeFreeProperty(prop);
	}
	log_err("drm property %s not found", name);
	return 0;
}

static const char *drm_mode_prop_name(uint32_t type)
{
	switch (type) {
	case DRM_MODE_OBJECT_CONNECTOR:
		return "connector";
	case DRM_MODE_OBJECT_PLANE:
		return "plane";
	case DRM_MODE_OBJECT_CRTC:
		return "CRTC";
	default:
		return "unknown type";
	}
}

static void modeset_get_object_properties(int fd, struct drm_object *obj, uint32_t type)
{
	unsigned int i;

	obj->props = drmModeObjectGetProperties(fd, obj->id, type);
	if (!obj->props) {
		log_err("cannot get %s %d properties: %s\n", drm_mode_prop_name(type), obj->id,
			strerror(errno));
		return;
	}

	obj->props_info = calloc(obj->props->count_props, sizeof(obj->props_info));
	for (i = 0; i < obj->props->count_props; i++)
		obj->props_info[i] = drmModeGetProperty(fd, obj->props->props[i]);
}

static int set_drm_object_property(drmModeAtomicReq *req, struct drm_object *obj, const char *name,
				   uint64_t value)
{
	int i;
	uint32_t prop_id = 0;

	for (i = 0; i < obj->props->count_props; i++) {
		if (!strcmp(obj->props_info[i]->name, name)) {
			prop_id = obj->props_info[i]->prop_id;
			break;
		}
	}

	if (prop_id == 0) {
		log_err("no object property: %s\n", name);
		return -EINVAL;
	}

	return drmModeAtomicAddProperty(req, obj->id, prop_id, value);
}

static bool is_crtc_in_use(struct video *video, uint32_t crtc_id)
{
	struct display *disp;
	struct drm_display *ddrm;

	dlist_for_each_entry(disp, &video->displays, list)
	{
		ddrm = disp->data;
		if (ddrm->crtc.id == crtc_id)
			return true;
	}
	return false;
}

static bool is_plane_in_use(struct video *video, uint32_t plane_id)
{
	struct display *disp;
	struct drm_display *ddrm;

	dlist_for_each_entry(disp, &video->displays, list)
	{
		ddrm = disp->data;
		if (ddrm->plane.id == plane_id || ddrm->cursor_plane.id == plane_id)
			return true;
	}
	return false;
}

static int get_crtc_index(drmModeRes *res, uint32_t crtc_id)
{
	int i;
	for (i = 0; i < res->count_crtcs; ++i)
		if (res->crtcs[i] == crtc_id)
			return i;

	log_err("Can't find CRTC index for CRTC %d", crtc_id);
	return 0;
}

static int modeset_find_crtc(struct video *video, int fd, drmModeRes *res, drmModeConnector *conn,
			     struct drm_display *ddrm)
{
	drmModeEncoder *enc;
	unsigned int i, j;

	/* first try the currently connected encoder+crtc */
	if (conn->encoder_id)
		enc = drmModeGetEncoder(fd, conn->encoder_id);
	else
		enc = NULL;

	if (enc) {
		if (enc->crtc_id && !is_crtc_in_use(video, enc->crtc_id)) {
			ddrm->crtc.id = enc->crtc_id;
			drmModeFreeEncoder(enc);
			ddrm->crtc_index = get_crtc_index(res, ddrm->crtc.id);
			return 0;
		}
		drmModeFreeEncoder(enc);
	}

	/* If the connector is not currently bound to an encoder or if the
	 * encoder+crtc is already used by another connector (actually unlikely
	 * but lets be safe), iterate all other available encoders to find a
	 * matching CRTC.
	 */
	for (i = 0; i < conn->count_encoders; ++i) {
		enc = drmModeGetEncoder(fd, conn->encoders[i]);
		if (!enc) {
			log_err("cannot retrieve encoder %u:%u (%d): %m\n", i, conn->encoders[i],
				errno);
			continue;
		}

		/* iterate all global CRTCs */
		for (j = 0; j < res->count_crtcs; ++j) {
			/* check whether this CRTC works with the encoder */
			if (!(enc->possible_crtcs & (1 << j)))
				continue;

			/* check that no other output already uses this CRTC */
			if (is_crtc_in_use(video, res->crtcs[j]))
				continue;

			log_info("crtc %u found for encoder %u, will need full modeset\n",
				 res->crtcs[j], conn->encoders[i]);
			drmModeFreeEncoder(enc);
			ddrm->crtc.id = res->crtcs[j];
			ddrm->crtc_index = j;
			return 0;
		}
		drmModeFreeEncoder(enc);
	}
	log_err("cannot find suitable crtc for connector %u\n", conn->connector_id);
	return -ENOENT;
}

static int modeset_find_plane(int fd, struct display *disp)
{
	struct drm_display *ddrm = disp->data;
	drmModePlaneResPtr plane_res;
	uint32_t crtc_mask;
	int primary_prio = -1, primary_crtcs = INT_MAX;
	int cursor_prio = -1, cursor_crtcs = INT_MAX;
	bool primary_damage = false;
	unsigned int i;
	int ret = -EINVAL;

	if (ddrm->crtc_index >= 32)
		return -EINVAL;
	crtc_mask = 1U << ddrm->crtc_index;

	plane_res = drmModeGetPlaneResources(fd);
	if (!plane_res) {
		log_err("drmModeGetPlaneResources failed: %s\n", strerror(errno));
		return -ENOENT;
	}

	for (i = 0; i < plane_res->count_planes; i++) {
		uint32_t plane_id = plane_res->planes[i];
		uint64_t plane_type;
		int prio, n_crtcs;

		if (is_plane_in_use(disp->video, plane_id))
			continue;

		drmModePlanePtr plane = drmModeGetPlane(fd, plane_id);
		if (!plane) {
			log_err("drmModeGetPlane(%u) failed: %s\n", plane_id, strerror(errno));
			continue;
		}

		/*
		 * Only consider planes compatible with this CRTC that are either
		 * already attached to it or currently unattached; moving an active
		 * plane directly from another CRTC in one atomic commit fails with
		 * -EINVAL in the kernel. Prefer an already-attached plane, and
		 * break ties toward planes with fewer possible_crtcs so shared
		 * planes remain available for other CRTCs.
		 */
		if ((plane->possible_crtcs & crtc_mask) &&
		    (plane->crtc_id == ddrm->crtc.id || plane->crtc_id == 0)) {
			drmModeObjectPropertiesPtr props =
				drmModeObjectGetProperties(fd, plane_id, DRM_MODE_OBJECT_PLANE);

			if (!props) {
				drmModeFreePlane(plane);
				continue;
			}

			prio = (plane->crtc_id == ddrm->crtc.id) ? 1 : 0;
			n_crtcs = __builtin_popcount(plane->possible_crtcs);
			plane_type = get_property_value(fd, props, "type");
			if (plane_type == DRM_PLANE_TYPE_PRIMARY &&
			    (prio > primary_prio ||
			     (prio == primary_prio && n_crtcs < primary_crtcs))) {
				primary_prio = prio;
				primary_crtcs = n_crtcs;
				ddrm->plane.id = plane_id;
				primary_damage = get_property_id(fd, props, "FB_DAMAGE_CLIPS") > 0;
				ret = 0;
			} else if (plane_type == DRM_PLANE_TYPE_CURSOR &&
				   (prio > cursor_prio ||
				    (prio == cursor_prio && n_crtcs < cursor_crtcs))) {
				cursor_prio = prio;
				cursor_crtcs = n_crtcs;
				ddrm->cursor_plane.id = plane_id;
			}
			drmModeFreeObjectProperties(props);
		}
		drmModeFreePlane(plane);
	}
	drmModeFreePlaneResources(plane_res);

	if (primary_prio >= 0) {
		if (primary_damage)
			disp->flags |= DISPLAY_DAMAGE;
		log_debug("found primary plane, id: %d damage support: %s\n", ddrm->plane.id,
			  disp->flags & DISPLAY_DAMAGE ? "yes" : "no");
	} else {
		log_warn("couldn't find a primary plane\n");
	}

	if (cursor_prio >= 0)
		log_debug("found cursor plane, id: %d\n", ddrm->cursor_plane.id);

	return ret;
}

/*
 * When switching from a GUI to kmscon VT, the mouse cursor and overlay planes can stay in the
 * middle of the screen so force disable all cursor/overlay planes.
 */
static void modeset_clear_cursor_and_overlays(drmModeAtomicReq *req, int fd)
{
	drmModePlaneResPtr plane_res;
	int i;

	plane_res = drmModeGetPlaneResources(fd);
	if (!plane_res)
		return;

	/* iterates through all planes of a certain device */
	for (i = 0; (i < plane_res->count_planes); i++) {
		int plane_id = plane_res->planes[i];

		drmModePlanePtr plane = drmModeGetPlane(fd, plane_id);
		if (!plane) {
			log_err("drmModeGetPlane(%u) failed: %s\n", plane_id, strerror(errno));
			continue;
		}
		drmModeObjectPropertiesPtr props =
			drmModeObjectGetProperties(fd, plane_id, DRM_MODE_OBJECT_PLANE);
		if (props) {
			uint64_t plane_type = get_property_value(fd, props, "type");
			if (plane_type == DRM_PLANE_TYPE_CURSOR ||
			    plane_type == DRM_PLANE_TYPE_OVERLAY) {
				uint32_t prop_id = get_property_id(fd, props, "CRTC_ID");

				if (drmModeAtomicAddProperty(req, plane_id, prop_id, 0) < 0)
					log_warn("Unable to set CRTC_ID to disable cursor/overlay");

				prop_id = get_property_id(fd, props, "FB_ID");
				if (drmModeAtomicAddProperty(req, plane_id, prop_id, 0) < 0)
					log_warn("Unable to set FB_ID to disable cursor/overlay");
			}
		}

		drmModeFreeObjectProperties(props);
		drmModeFreePlane(plane);
	}
	drmModeFreePlaneResources(plane_res);
}

static int cursor_create_buffer(int fd, struct drm_cursor *cursor)
{
	uint32_t handles[4], pitches[4], offsets[4];
	uint64_t mmap_offset;
	int ret;

	if (drmModeCreateDumbBuffer(fd, cursor->width, cursor->height, 32, 0, &cursor->bo_handle,
				    &cursor->stride, &cursor->map_size)) {
		log_err("cannot create cursor dumb buffer %dx%d", cursor->width, cursor->height);
		return -EFAULT;
	}

	handles[0] = cursor->bo_handle;
	handles[1] = handles[2] = handles[3] = 0;
	pitches[0] = cursor->stride;
	pitches[1] = pitches[2] = pitches[3] = 0;
	offsets[0] = offsets[1] = offsets[2] = offsets[3] = 0;

	ret = drmModeAddFB2(fd, cursor->width, cursor->height, DRM_FORMAT_ARGB8888, handles,
			    pitches, offsets, &cursor->fb_id, 0);
	if (ret) {
		log_err("cannot create cursor framebuffer %d", ret);
		goto err_buf;
	}

	ret = drmModeMapDumbBuffer(fd, cursor->bo_handle, &mmap_offset);
	if (ret) {
		log_err("cannot map cursor dumb buffer %d", ret);
		goto err_fb;
	}

	cursor->map =
		mmap(0, cursor->map_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, mmap_offset);
	if (cursor->map == MAP_FAILED) {
		log_err("cannot mmap cursor dumb buffer %d", ret);
		cursor->map = NULL;
		goto err_fb;
	}

	memset(cursor->map, 0, cursor->map_size);
	return 0;

err_fb:
	drmModeRmFB(fd, cursor->fb_id);
	cursor->fb_id = 0;
err_buf:
	drmModeDestroyDumbBuffer(fd, cursor->bo_handle);
	cursor->bo_handle = 0;
	return -EFAULT;
}

static void cursor_destroy_buffer(int fd, struct drm_cursor *cursor)
{
	if (cursor->fb_id) {
		drmModeRmFB(fd, cursor->fb_id);
		cursor->fb_id = 0;
	}
	if (cursor->bo_handle) {
		drmModeDestroyDumbBuffer(fd, cursor->bo_handle);
		cursor->bo_handle = 0;
	}
}

int drm_display_setup_cursor(struct display *disp, const uint32_t *pixels, unsigned int width,
			     unsigned int height, int hot_x, int hot_y)
{
	struct drm_display *ddrm = disp->data;
	struct drm_video *vdrm = disp->video->data;
	struct drm_cursor *cursor = &ddrm->cursor;
	uint64_t cap_w, cap_h;
	uint32_t *dst;
	unsigned int pitch, x, y, copy_w, copy_h;
	int ret;

	if (!pixels)
		return -EINVAL;

	if (!ddrm->cursor_plane.id)
		return -EOPNOTSUPP;

	if (cursor->active)
		drm_display_destroy_cursor(disp);

	if (drmGetCap(vdrm->fd, DRM_CAP_CURSOR_WIDTH, &cap_w) < 0)
		return -EOPNOTSUPP;
	if (drmGetCap(vdrm->fd, DRM_CAP_CURSOR_HEIGHT, &cap_h) < 0)
		return -EOPNOTSUPP;

	cursor->width = min(cap_w, VIDEO_CURSOR_MAX_SIZE);
	cursor->height = min(cap_h, VIDEO_CURSOR_MAX_SIZE);

	ret = cursor_create_buffer(vdrm->fd, cursor);
	if (ret)
		return ret;

	dst = (uint32_t *)cursor->map;
	pitch = cursor->stride / 4;
	copy_w = min(width, cursor->width);
	copy_h = min(height, cursor->height);

	for (y = 0; y < copy_h; y++) {
		for (x = 0; x < copy_w; x++) {
			dst[y * pitch + x] = pixels[y * width + x];
		}
	}
	munmap(cursor->map, cursor->map_size);
	cursor->map = NULL;
	cursor->map_size = 0;

	cursor->hot_x = hot_x;
	cursor->hot_y = hot_y;
	cursor->active = true;
	cursor->visible = false;

	return 0;
}

void drm_display_destroy_cursor(struct display *disp)
{
	struct drm_display *ddrm = disp->data;
	struct drm_video *vdrm = disp->video->data;
	struct drm_cursor *cursor = &ddrm->cursor;

	if (!cursor->active)
		return;

	if (cursor->visible)
		drm_display_hide_cursor(disp);

	cursor_destroy_buffer(vdrm->fd, cursor);
	cursor->active = false;
}

int drm_display_show_cursor(struct display *disp, int32_t x, int32_t y)
{
	struct drm_display *ddrm = disp->data;
	struct drm_cursor *cursor = &ddrm->cursor;

	if (!cursor->active)
		return -EINVAL;

	if (cursor->visible && cursor->x == x && cursor->y == y)
		return 0;

	cursor->x = x;
	cursor->y = y;
	cursor->visible = true;
	cursor->dirty = true;

	return 0;
}

int drm_display_hide_cursor(struct display *disp)
{
	struct drm_display *ddrm = disp->data;
	struct drm_cursor *cursor = &ddrm->cursor;

	if (!cursor->active || !cursor->visible)
		return 0;

	cursor->visible = false;
	cursor->dirty = true;

	return 0;
}

static void modeset_drm_object_fini(struct drm_object *obj)
{
	if (!obj->props)
		return;
	for (int i = 0; i < obj->props->count_props; i++)
		drmModeFreeProperty(obj->props_info[i]);
	free(obj->props_info);
	drmModeFreeObjectProperties(obj->props);
	obj->props = NULL;
}

static int modeset_setup_objects(int fd, struct drm_display *ddrm)
{
	struct drm_object *connector = &ddrm->connector;
	struct drm_object *crtc = &ddrm->crtc;
	struct drm_object *plane = &ddrm->plane;

	/* retrieve connector properties from the device */
	modeset_get_object_properties(fd, connector, DRM_MODE_OBJECT_CONNECTOR);
	if (!connector->props)
		goto out_conn;

	/* retrieve CRTC properties from the device */
	modeset_get_object_properties(fd, crtc, DRM_MODE_OBJECT_CRTC);
	if (!crtc->props)
		goto out_crtc;

	/* retrieve primary plane properties from the device */
	modeset_get_object_properties(fd, plane, DRM_MODE_OBJECT_PLANE);
	if (!plane->props)
		goto out_plane;

	if (ddrm->cursor_plane.id) {
		modeset_get_object_properties(fd, &ddrm->cursor_plane, DRM_MODE_OBJECT_PLANE);
		if (!ddrm->cursor_plane.props) {
			log_warn("cannot get cursor plane properties, disabling HW cursor");
			ddrm->cursor_plane.id = 0;
		}
	}

	return 0;

out_plane:
	modeset_drm_object_fini(crtc);
out_crtc:
	modeset_drm_object_fini(connector);
out_conn:
	return -ENOMEM;
}

void drm_display_free_properties(struct display *disp)
{
	struct drm_display *ddrm = disp->data;
	struct drm_video *vdrm = disp->video->data;

	drm_display_destroy_cursor(disp);

	modeset_drm_object_fini(&ddrm->connector);
	modeset_drm_object_fini(&ddrm->crtc);
	modeset_drm_object_fini(&ddrm->plane);
	modeset_drm_object_fini(&ddrm->cursor_plane);

	drmModeDestroyPropertyBlob(vdrm->fd, ddrm->mode_blob_id);
}

/* Set the properties of the cursor plane, if there is one */
static int prepare_cursor(drmModeAtomicReq *req, struct drm_display *ddrm, bool cursor_hotspot)
{
	struct drm_object *cp = &ddrm->cursor_plane;
	struct drm_cursor *cursor = &ddrm->cursor;

	if (!cp->id)
		return 0;

	if (cursor->active && cursor->visible) {
		if (cursor_hotspot) {
			if (set_drm_object_property(req, cp, "HOTSPOT_X", cursor->hot_x) < 0)
				return -1;
			if (set_drm_object_property(req, cp, "HOTSPOT_Y", cursor->hot_y) < 0)
				return -1;
		}
		if (set_drm_object_property(req, cp, "FB_ID", cursor->fb_id) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "CRTC_ID", ddrm->crtc.id) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "SRC_X", 0) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "SRC_Y", 0) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "SRC_W", (uint64_t)cursor->width << 16) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "SRC_H", (uint64_t)cursor->height << 16) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "CRTC_X", cursor->x - cursor->hot_x) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "CRTC_Y", cursor->y - cursor->hot_y) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "CRTC_W", cursor->width) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "CRTC_H", cursor->height) < 0)
			return -1;
	} else {
		if (set_drm_object_property(req, cp, "FB_ID", 0) < 0)
			return -1;
		if (set_drm_object_property(req, cp, "CRTC_ID", 0) < 0)
			return -1;
	}

	return 0;
}

int drm_prepare_commit(int fd, struct drm_display *ddrm, drmModeAtomicReq *req, uint32_t fb,
		       uint32_t width, uint32_t height, bool cursor_hotspot)
{
	struct drm_object *plane = &ddrm->plane;

	if (req == NULL) {
		/* Legacy modeset */
		ddrm->fb_id = fb;
		return 0;
	}

	/* set id of the CRTC id that the connector is using */
	if (set_drm_object_property(req, &ddrm->connector, "CRTC_ID", ddrm->crtc.id) < 0)
		return -1;

	/* set the mode id of the CRTC; this property receives the id of a blob
	 * property that holds the struct that actually contains the mode info */
	if (set_drm_object_property(req, &ddrm->crtc, "MODE_ID", ddrm->mode_blob_id) < 0)
		return -1;

	/* set the CRTC object as active */
	if (set_drm_object_property(req, &ddrm->crtc, "ACTIVE", 1) < 0)
		return -1;

	/* set properties of the plane related to the CRTC and the framebuffer */
	if (set_drm_object_property(req, plane, "FB_ID", fb) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "CRTC_ID", ddrm->crtc.id) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "SRC_X", 0) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "SRC_Y", 0) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "SRC_W", width << 16) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "SRC_H", height << 16) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "CRTC_X", 0) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "CRTC_Y", 0) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "CRTC_W", width) < 0)
		return -1;
	if (set_drm_object_property(req, plane, "CRTC_H", height) < 0)
		return -1;

	if (ddrm->damage_blob_id) {
		if (set_drm_object_property(req, plane, "FB_DAMAGE_CLIPS", ddrm->damage_blob_id) <
		    0) {
			log_warn("Cannot set FB_DAMAGE_CLIPS");
			return -1;
		}
	}

	return prepare_cursor(req, ddrm, cursor_hotspot);
}

static void free_damage_blob(int fd, struct drm_display *ddrm)
{
	if (!ddrm->damage_blob_id)
		return;
	if (drmModeDestroyPropertyBlob(fd, ddrm->damage_blob_id))
		log_warn("Failed to destroy damage property blob");
	ddrm->damage_blob_id = 0;
}

static int dpms_to_drm(enum display_dpms dpms)
{
	switch (dpms) {
	case DPMS_ON:
		return DRM_MODE_DPMS_ON;
	case DPMS_STANDBY:
		return DRM_MODE_DPMS_STANDBY;
	case DPMS_SUSPEND:
		return DRM_MODE_DPMS_SUSPEND;
	case DPMS_OFF:
		return DRM_MODE_DPMS_OFF;
	default:
		log_err("Wrong DPMS value %d", dpms);
		return -EINVAL;
	}
}

static enum display_dpms drm_to_dpms(int state)
{
	switch (state) {
	case DRM_MODE_DPMS_ON:
		return DPMS_ON;
	case DRM_MODE_DPMS_STANDBY:
		return DPMS_STANDBY;
	case DRM_MODE_DPMS_SUSPEND:
		return DPMS_SUSPEND;
	case DRM_MODE_DPMS_OFF:
	default:
		return DPMS_OFF;
	}
}

static int drm_set_dpms(int fd, uint32_t conn_id, int state)
{
	int i, ret, set;
	drmModeConnector *conn;
	drmModePropertyRes *prop;

	set = dpms_to_drm(state);
	if (set < 0)
		return set;

	conn = drmModeGetConnector(fd, conn_id);
	if (!conn) {
		log_err("cannot get display connector");
		return -EFAULT;
	}

	ret = state;
	for (i = 0; i < conn->count_props; ++i) {
		prop = drmModeGetProperty(fd, conn->props[i]);
		if (!prop) {
			log_error("cannot get DRM property (%d): %m", errno);
			continue;
		}

		if (!strcmp(prop->name, "DPMS")) {
			ret = drmModeConnectorSetProperty(fd, conn_id, prop->prop_id, set);
			if (ret) {
				log_warn("cannot set DPMS %d", ret);
				ret = -EFAULT;
			}
			drmModeFreeProperty(prop);
			break;
		}
		drmModeFreeProperty(prop);
	}

	if (i == conn->count_props) {
		log_warn("display does not support DPMS");
		ret = DPMS_UNKNOWN;
	}

	drmModeFreeConnector(conn);
	return ret;
}

static int drm_get_dpms(int fd, drmModeConnector *conn)
{
	int i, ret;
	drmModePropertyRes *prop;

	for (i = 0; i < conn->count_props; ++i) {
		prop = drmModeGetProperty(fd, conn->props[i]);
		if (!prop) {
			log_error("cannot get DRM property (%d): %m", errno);
			continue;
		}

		if (!strcmp(prop->name, "DPMS")) {
			ret = drm_to_dpms(conn->prop_values[i]);
			drmModeFreeProperty(prop);
			return ret;
		}
		drmModeFreeProperty(prop);
	}
	log_warn("display does not support DPMS");
	/* For drm, DPMS_UNKNOWN means unsupported */
	return DPMS_UNKNOWN;
}

/*
 * Displays the kernel marks as "non-desktop", like VR headsets, are driven by
 * one program through a DRM lease. The kernel's own console skips them too.
 */
static bool is_non_desktop(int fd, drmModeConnector *conn)
{
	int i;
	bool ret;
	drmModePropertyRes *prop;

	for (i = 0; i < conn->count_props; ++i) {
		prop = drmModeGetProperty(fd, conn->props[i]);
		if (!prop)
			continue;

		if (!strcmp(prop->name, "non-desktop")) {
			ret = conn->prop_values[i] != 0;
			drmModeFreeProperty(prop);
			return ret;
		}
		drmModeFreeProperty(prop);
	}
	return false;
}

int drm_display_set_dpms(struct display *disp, enum display_dpms dpms)
{
	int set;
	struct drm_display *ddrm = disp->data;
	struct drm_video *vdrm = disp->video->data;

	set = dpms_to_drm(dpms);

	if (disp->dpms == set || disp->dpms == DPMS_UNKNOWN)
		return 0;

	log_info("setting DPMS of display %s to %s\n", disp->name, dpms_to_name(dpms));

	if (drm_set_dpms(vdrm->fd, ddrm->connector.id, dpms))
		return -EFAULT;

	disp->dpms = dpms;
	return 0;
}

void drm_display_set_damage(struct display *disp, size_t n_rect, struct video_rect *damages)
{
	struct drm_video *vdrm = disp->video->data;
	struct drm_display *ddrm = disp->data;
	int ret;

	if (ddrm->damage_blob_id)
		free_damage_blob(vdrm->fd, ddrm);

	// Don't pass damage clip after a modeset.
	if (disp->flags & DISPLAY_NEED_REDRAW)
		return;

	if (!n_rect || !(disp->flags & DISPLAY_DAMAGE))
		return;
	ret = drmModeCreatePropertyBlob(vdrm->fd, damages, n_rect * sizeof(*damages),
					&ddrm->damage_blob_id);
	if (ret)
		log_warn("Cannot create damage property %d, [%zu]", ret, n_rect);
}

bool drm_display_has_damage(struct display *disp)
{
	struct drm_display *ddrm = disp->data;

	return ddrm->damage_blob_id != 0;
}

int drm_display_wait_pflip(struct display *disp)
{
	struct video *video = disp->video;
	int ret;
	unsigned int timeout = 1000; /* 1s */

	if ((disp->flags & DISPLAY_PFLIP) || !(disp->flags & DISPLAY_VSYNC))
		return 0;

	do {
		ret = drm_video_wait_pflip(video, &timeout);
		if (ret < 1)
			break;
		else if ((disp->flags & DISPLAY_PFLIP))
			break;
	} while (timeout > 0);

	if (ret < 0)
		return ret;
	if (ret == 0 || !timeout) {
		log_warning("timeout waiting for page-flip on display %p", disp);
		return -ETIMEDOUT;
	}

	return 0;
}

static int perform_modeset(struct video *video)
{
	drmModeAtomicReq *req;
	struct drm_video *vdrm = video->data;
	struct display *disp;
	struct drm_display *ddrm;
	size_t num_prepared = 0;
	size_t i = 0;
	int flags;
	int ret = 0;
	bool refs_taken = false;

	/* prepare modeset on all outputs */
	req = drmModeAtomicAlloc();
	if (!req)
		return -ENOMEM;

	modeset_clear_cursor_and_overlays(req, vdrm->fd);

	dlist_for_each_entry(disp, &video->displays, list)
	{
		ddrm = disp->data;

		drm_display_wait_pflip(disp);

		log_info("Preparing modeset for %s at %dx%d\n", disp->name,
			 ddrm->current_mode->hdisplay, ddrm->current_mode->vdisplay);

		ret = ddrm->prepare_modeset(disp, req);
		if (ret < 0)
			break;
		++num_prepared;
	}
	if (ret < 0) {
		log_err("prepare atomic commit failed, %d\n", ret);
		goto err_commit;
	}

	/* perform test-only atomic commit */
	flags = DRM_MODE_ATOMIC_TEST_ONLY | DRM_MODE_ATOMIC_ALLOW_MODESET;
	ret = drmModeAtomicCommit(vdrm->fd, req, flags, NULL);
	if (ret < 0) {
		log_err("test-only atomic commit failed, %d\n", ret);
		ret = -EAGAIN;
		goto err_commit;
	}

	dlist_for_each_entry(disp, &video->displays, list)
	{
		display_ref(disp);
	}
	refs_taken = true;

	/* initial modeset on all outputs */
	flags = DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_PAGE_FLIP_EVENT;
	ret = drmModeAtomicCommit(vdrm->fd, req, flags, video);
	if (ret < 0)
		log_err("modeset atomic commit failed, %d\n", ret);

err_commit:
	drmModeAtomicFree(req);

	i = 0;
	dlist_for_each_entry(disp, &video->displays, list)
	{
		if (i++ >= num_prepared)
			break;
		ddrm = disp->data;
		ddrm->done_modeset(disp, ret);
		if (ret) {
			if (refs_taken)
				display_unref(disp);
		} else
			disp->flags |= DISPLAY_ONLINE | DISPLAY_VSYNC | DISPLAY_NEED_REDRAW;
	}
	return ret;
}

static int legacy_modeset(struct video *video)
{
	struct drm_video *vdrm = video->data;
	struct display *disp;
	struct drm_display *ddrm;
	int ret;

	dlist_for_each_entry(disp, &video->displays, list)
	{
		ddrm = disp->data;

		drm_display_wait_pflip(disp);

		log_info("Preparing modeset for %s at %dx%d\n", disp->name,
			 ddrm->current_mode->hdisplay, ddrm->current_mode->vdisplay);

		ret = ddrm->prepare_modeset(disp, NULL);
		if (ret < 0)
			continue;
		// Clean up kms hardware cursor from display sessions that don't properly
		// clean themselves up`
		if (drmModeSetCursor(vdrm->fd, ddrm->crtc.id, 0, 0, 0))
			log_warn("cannot hide hardware cursor");

		ret = drmModeSetCrtc(vdrm->fd, ddrm->crtc.id, ddrm->fb_id, 0, 0,
				     &ddrm->connector.id, 1, ddrm->current_mode);

		ddrm->done_modeset(disp, ret);
		if (ret) {
			log_error("cannot set DRM-CRTC (%d): %m", errno);
			continue;
		}
		disp->flags |= DISPLAY_ONLINE | DISPLAY_NEED_REDRAW;
	}
	return 0;
}

static int try_modeset(struct video *video)
{
	struct display *disp;
	struct drm_display *ddrm;
	struct drm_video *vdrm = video->data;
	int ret;

	if (vdrm->legacy)
		ret = legacy_modeset(video);
	else
		ret = perform_modeset(video);

	if (ret != -EAGAIN)
		return ret;

	if (dlist_empty(&video->displays))
		return ret;

	/* Retry with default mode for all display */
	dlist_for_each_entry(disp, &video->displays, list)
	{
		ddrm = disp->data;
		ddrm->previous_mode = ddrm->current_mode;
		ddrm->current_mode = &ddrm->default_mode;
	}
	if (vdrm->legacy)
		ret = legacy_modeset(video);
	else
		ret = perform_modeset(video);

	dlist_for_each_entry(disp, &video->displays, list)
	{
		ddrm = disp->data;
		if (ret)
			ddrm->current_mode = ddrm->previous_mode;
		ddrm->previous_mode = NULL;
	}

	return ret;
}

static int legacy_pageflip(int fd, struct display *disp, uint32_t fb)
{
	struct drm_display *ddrm = disp->data;
	int ret;

	ret = drmModePageFlip(fd, ddrm->crtc.id, fb, DRM_MODE_PAGE_FLIP_EVENT, disp->video);
	if (ret)
		log_warn("cannot page-flip on DRM-CRTC (%d): %m", ret);
	return ret;
}

static int pageflip(int fd, struct display *disp, uint32_t fb)
{
	struct drm_display *ddrm = disp->data;
	struct drm_video *vdrm = disp->video->data;
	drmModeAtomicReq *req;
	int ret, flags;
	uint32_t width, height;

	/* prepare output for atomic commit */
	req = drmModeAtomicAlloc();

	height = disp->height;
	width = disp->width;

	ret = drm_prepare_commit(fd, ddrm, req, fb, width, height, vdrm->cursor_hotspot);
	if (ret) {
		log_warn("prepare atomic pageflip failed for [%s], %d\n", disp->name, ret);
		return -EINVAL;
	}

	flags = DRM_MODE_PAGE_FLIP_EVENT | DRM_MODE_ATOMIC_NONBLOCK;
	ret = drmModeAtomicCommit(fd, req, flags, disp->video);
	drmModeAtomicFree(req);

	if (ret < 0) {
		log_warn("atomic pageflip failed for [%s], %d\n", disp->name, ret);
		return ret;
	}
	free_damage_blob(fd, ddrm);
	ddrm->cursor.dirty = false;
	return 0;
}

int drm_display_swap(struct display *disp, uint32_t fb)
{
	struct drm_video *vdrm = disp->video->data;
	int ret;

	if (disp->dpms != DPMS_ON)
		return -EINVAL;

	if ((disp->flags & DISPLAY_VSYNC))
		return -EBUSY;

	if (vdrm->legacy)
		ret = legacy_pageflip(vdrm->fd, disp, fb);
	else
		ret = pageflip(vdrm->fd, disp, fb);
	if (ret) {
		/* The frame drawn for this swap is not shown, so the buffers no
		 * longer hold what the renderer's damage tracking expects: redraw
		 * everything on the next frames. */
		disp->flags |= DISPLAY_NEED_REDRAW;
		return ret;
	}

	/* take a ref on display, so that it won't get free before the pageflip
	 * callback occurs */
	display_ref(disp);
	disp->flags |= DISPLAY_VSYNC;
	disp->flags &= ~DISPLAY_NEED_REDRAW;

	return 0;
}

bool drm_is_swapping(struct display *disp)
{
	return (disp->flags & DISPLAY_VSYNC) != 0;
}

/*
 * Apply the cursor changes with an atomic commit of the cursor plane only, so
 * the screen doesn't need to be redrawn. It completes like a page flip, so the
 * next swap waits for it. If a page flip is pending, the changes are applied
 * when it completes.
 */
int drm_display_update_cursor(struct display *disp)
{
	struct drm_display *ddrm = disp->data;
	struct drm_video *vdrm = disp->video->data;
	drmModeAtomicReq *req;
	int ret;

	if (vdrm->legacy || !ddrm->cursor_plane.id)
		return -EOPNOTSUPP;

	if (!ddrm->cursor.dirty || (disp->flags & DISPLAY_VSYNC))
		return 0;

	if (disp->dpms != DPMS_ON)
		return -EINVAL;

	req = drmModeAtomicAlloc();
	if (!req)
		return -ENOMEM;

	ret = prepare_cursor(req, ddrm, vdrm->cursor_hotspot);
	if (!ret)
		ret = drmModeAtomicCommit(vdrm->fd, req,
					  DRM_MODE_PAGE_FLIP_EVENT | DRM_MODE_ATOMIC_NONBLOCK,
					  disp->video);
	drmModeAtomicFree(req);
	if (ret < 0)
		return ret;

	ddrm->cursor.dirty = false;
	/* released in display_event(), like for a page flip */
	display_ref(disp);
	disp->flags |= DISPLAY_VSYNC;
	return 0;
}

static void drm_display_pflip(struct display *disp)
{
	struct drm_video *vdrm = disp->video->data;

	disp->flags &= ~(DISPLAY_PFLIP | DISPLAY_VSYNC);
	if (vdrm->page_flip)
		vdrm->page_flip(disp);

	PAGEFLIP_CB(disp);

	/* the cursor moved while the page flip was pending, and no new frame
	 * was drawn */
	drm_display_update_cursor(disp);
}

static void display_event(int fd, unsigned int frame, unsigned int sec, unsigned int usec,
			  unsigned int crtc_id, void *data)
{
	struct video *video = data;
	struct display *disp;
	struct drm_display *ddrm;

	dlist_for_each_entry(disp, &video->displays, list)
	{
		ddrm = disp->data;
		if (ddrm->crtc.id == crtc_id) {
			if (disp->flags & DISPLAY_VSYNC)
				disp->flags |= DISPLAY_PFLIP;

			display_unref(disp);
			return;
		}
	}
	log_warning("Received display event for an unknown display crtc_id: %d", crtc_id);
}

static int drm_video_read_events(struct video *video)
{
	struct drm_video *vdrm = video->data;
	drmEventContext ev = {0};
	int ret;

	/* TODO: DRM subsystem does not support non-blocking reads and it also
	 * doesn't return 0/-1 if the device is dead. This can lead to serious
	 * deadlocks in userspace if we read() after a device was unplugged. Fix
	 * this upstream and then make this code actually loop. */
	ev.version = DRM_EVENT_CONTEXT_VERSION;
	ev.page_flip_handler2 = display_event;
	errno = 0;
	ret = drmHandleEvent(vdrm->fd, &ev);

	if (ret < 0 && errno != EAGAIN)
		return -EFAULT;

	return 0;
}

static void do_pflips(struct ev_eloop *eloop, void *unused, void *data)
{
	struct video *video = data;
	struct display *disp;

	dlist_for_each_entry(disp, &video->displays, list)
	{
		if ((disp->flags & DISPLAY_PFLIP))
			drm_display_pflip(disp);
	}
}

static void io_event(struct ev_fd *fd, int mask, void *data)
{
	struct video *video = data;
	struct drm_video *vdrm = video->data;
	struct display *disp;
	int ret;

	/* TODO: forward HUP to caller */
	if (mask & (EV_HUP | EV_ERR)) {
		log_err("error or hangup on DRM fd");
		ev_eloop_rm_fd(vdrm->efd);
		vdrm->efd = NULL;
		return;
	}

	if (!(mask & EV_READABLE))
		return;

	ret = drm_video_read_events(video);
	if (ret)
		return;

	dlist_for_each_entry(disp, &video->displays, list)
	{
		if ((disp->flags & DISPLAY_PFLIP))
			drm_display_pflip(disp);
	}
}

static void vt_timeout(struct ev_timer *timer, uint64_t exp, void *data)
{
	struct video *video = data;
	struct drm_video *vdrm = video->data;
	struct display *disp;
	int r;

	r = drm_video_wake_up(video);
	if (!r) {
		ev_timer_update(vdrm->vt_timer, NULL);
		dlist_for_each_entry(disp, &video->displays, list)
		{
			disp->video->cb->refresh_disp(disp->video->cb_data, disp);
		}
	} else {
		vdrm->vt_timeout_retries++;
		if (vdrm->vt_timeout_retries >= MAX_VT_TIMEOUT_RETRIES) {
			log_err("vt_timeout: failed to wake up after %d retries\n",
				MAX_VT_TIMEOUT_RETRIES);
			ev_timer_update(vdrm->vt_timer, NULL);
		}
	}
}

void drm_video_arm_vt_timer(struct video *video)
{
	struct drm_video *vdrm = video->data;
	struct itimerspec spec;

	vdrm->vt_timeout_retries = 0;

	spec.it_value.tv_sec = 0;
	spec.it_value.tv_nsec = 50L * 1000L * 1000L; /* 50ms */
	spec.it_interval = spec.it_value;

	ev_timer_update(vdrm->vt_timer, &spec);
}

void drm_video_disarm_vt_timer(struct video *video)
{
	struct drm_video *vdrm = video->data;

	ev_timer_update(vdrm->vt_timer, NULL);
	ev_timer_drain(vdrm->vt_timer, NULL);
}

static int set_drm_master(struct drm_video *vdrm)
{
	int ret;

	if (drmIsMaster(vdrm->fd))
		return 0;

	ret = drmSetMaster(vdrm->fd);
	if (ret)
		log_err("Cannot set drm master for %s (Error %m)", vdrm->name);
	return ret;
}

static void drop_drm_master(struct drm_video *vdrm)
{
	if (drmIsMaster(vdrm->fd))
		if (drmDropMaster(vdrm->fd))
			log_err("Cannot drop drm master for %s (Error %m)", vdrm->name);
}

int drm_video_init(struct video *video, int fd, const struct display_ops *display_ops,
		   drm_page_flip_t pflip, void *data)
{
	struct drm_video *vdrm;
	drmVersionPtr version;
	int ret;

	vdrm = calloc(1, sizeof(*vdrm));
	if (!vdrm)
		return -ENOMEM;
	video->data = vdrm;
	vdrm->data = data;
	vdrm->page_flip = pflip;
	vdrm->display_ops = display_ops;
	vdrm->fd = fd;
	vdrm->name = drmGetPrimaryDeviceNameFromFd(fd);

	version = drmGetVersion(fd);
	log_info("new drm device via %s, using driver %s\n", vdrm->name,
		 version ? version->name : "Unknown");
	drmFreeVersion(version);

	ret = drmSetClientCap(vdrm->fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
	if (ret) {
		log_err("Device %s doesn't support universal planes, using legacy", vdrm->name);
		vdrm->legacy = true;
	}

	ret = drmSetClientCap(vdrm->fd, DRM_CLIENT_CAP_ATOMIC, 1);
	if (ret) {
		log_warn("Device %s doesn't support atomic modesetting, using legacy", vdrm->name);
		vdrm->legacy = true;
	}

	/* support hardware cursor on VM */
	ret = drmSetClientCap(vdrm->fd, DRM_CLIENT_CAP_CURSOR_PLANE_HOTSPOT, 1);
	vdrm->cursor_hotspot = (ret == 0);

	ret = ev_eloop_new_fd(video->eloop, &vdrm->efd, vdrm->fd, EV_READABLE, io_event, video);
	if (ret)
		goto err_free_name;

	ret = shl_timer_new(&vdrm->timer);
	if (ret)
		goto err_fd;

	ret = ev_eloop_new_timer(video->eloop, &vdrm->vt_timer, NULL, vt_timeout, video);
	if (ret)
		goto err_timer;

	video->flags |= VIDEO_HOTPLUG;
	return 0;

err_timer:
	shl_timer_free(vdrm->timer);
err_fd:
	ev_eloop_rm_fd(vdrm->efd);
err_free_name:
	free(vdrm->name);
	free(vdrm);
	return ret;
}

void drm_video_destroy(struct video *video)
{
	struct drm_video *vdrm = video->data;

	ev_eloop_rm_timer(vdrm->vt_timer);
	ev_eloop_unregister_idle_cb(video->eloop, do_pflips, video, EV_SINGLE);
	shl_timer_free(vdrm->timer);
	ev_eloop_rm_fd(vdrm->efd);
	free(vdrm->name);
	free(vdrm);
}

static drmModeCrtc *get_current_crtc(int fd, uint32_t encoder_id)
{
	drmModeEncoder *enc = drmModeGetEncoder(fd, encoder_id);
	if (enc) {
		int crtc_id = enc->crtc_id;
		drmModeFreeEncoder(enc);
		return drmModeGetCrtc(fd, crtc_id);
	}
	return NULL;
}

static bool is_mode_null(drmModeModeInfoPtr mode)
{
	return mode->hdisplay == 0;
}

static void init_modes(struct display *disp, drmModeConnector *conn)
{
	struct video *video = disp->video;
	struct drm_video *vdrm = disp->video->data;
	struct drm_display *ddrm = disp->data;
	drmModeCrtc *current_crtc;
	drmModeModeInfoPtr mode;
	unsigned int width, height, rate;
	bool specified_mode;
	int i;

	current_crtc = get_current_crtc(vdrm->fd, conn->encoder_id);

	specified_mode =
		display_get_mode(video, video->pathname, disp->name, &width, &height, &rate);

	for (i = 0; i < conn->count_modes; ++i) {
		mode = &conn->modes[i];

		/* Use the mode marked as preferred, or the first if none is marked */
		if (is_mode_null(&ddrm->default_mode) || mode->type & DRM_MODE_TYPE_PREFERRED)
			ddrm->default_mode = *mode;

		/* Save the original KMS mode for later use */
		if (current_crtc &&
		    memcmp(&conn->modes[i], &current_crtc->mode, sizeof(conn->modes[i])) == 0)
			ddrm->original_mode = *mode;

		log_debug("MODE %d %dx%d@%d", i, mode->hdisplay, mode->vdisplay, mode->vrefresh);

		if (specified_mode && is_mode_null(&ddrm->desired_mode) &&
		    mode->hdisplay == width && mode->vdisplay == height &&
		    (!rate || mode->vrefresh == rate))
			ddrm->desired_mode = *mode;
	}
	if (current_crtc)
		drmModeFreeCrtc(current_crtc);

	/* A mode set in the configuration for this output wins over keep-mode */
	if (!is_mode_null(&ddrm->desired_mode))
		ddrm->current_mode = &ddrm->desired_mode;
	else if (video->use_original)
		ddrm->current_mode = &ddrm->original_mode;
	else
		ddrm->current_mode = &ddrm->default_mode;

	log_debug("Original mode %dx%d\n", ddrm->original_mode.hdisplay,
		  ddrm->original_mode.vdisplay);
	log_debug("Default mode %dx%d\n", ddrm->default_mode.hdisplay, ddrm->default_mode.vdisplay);
	log_debug("Desired mode %dx%d\n", ddrm->desired_mode.hdisplay, ddrm->desired_mode.vdisplay);
	log_debug("Trying mode %dx%d\n", ddrm->current_mode->hdisplay,
		  ddrm->current_mode->vdisplay);
}

static void bind_display(struct video *video, drmModeRes *res, drmModeConnector *conn)
{
	struct drm_video *vdrm = video->data;
	struct display *disp;
	struct drm_display *ddrm;
	const char *type_name;
	char name[64];
	int ret;

	type_name = drmModeGetConnectorTypeName(conn->connector_type);
	snprintf(name, sizeof(name), "%s-%d", type_name, conn->connector_type_id);

	ret = display_new(&disp, vdrm->display_ops, video, name);
	if (ret)
		return;
	ddrm = disp->data;
	init_modes(disp, conn);

	ddrm->connector.id = conn->connector_id;
	disp->dpms = drm_get_dpms(vdrm->fd, conn);
	log_info("display %s DPMS is %s", disp->name, dpms_to_name(disp->dpms));

	/* find a crtc for this connector */
	ret = modeset_find_crtc(video, vdrm->fd, res, conn, ddrm);
	if (ret) {
		log_err("no valid crtc for connector %u\n", conn->connector_id);
		goto err_unref;
	}

	if (!vdrm->legacy) {
		if (drmModeCreatePropertyBlob(vdrm->fd, ddrm->current_mode, sizeof(ddrm->mode),
					      &ddrm->mode_blob_id) != 0) {
			log_err("couldn't create a blob property\n");
			goto err_unref;
		}

		/* with a connector and crtc, find a primary plane */
		ret = modeset_find_plane(vdrm->fd, disp);
		if (ret) {
			log_err("no valid plane for crtc %u\n", ddrm->crtc.id);
			goto out_blob;
		}

		/* gather properties of our connector, CRTC and planes */
		ret = modeset_setup_objects(vdrm->fd, ddrm);
		if (ret) {
			log_err("cannot get plane properties\n");
			goto out_blob;
		}
	}
	disp->flags |= DISPLAY_AVAILABLE;
	display_bind(disp);

	display_unref(disp);
	return;

out_blob:
	drmModeDestroyPropertyBlob(vdrm->fd, ddrm->mode_blob_id);

err_unref:
	display_unref(disp);
	return;
}

int drm_video_hotplug(struct video *video, bool read_dpms, bool modeset)
{
	struct drm_video *vdrm = video->data;
	drmModeRes *res;
	drmModeConnector *conn;
	struct display *disp;
	struct drm_display *ddrm;
	int ret, i, dpms;
	struct dlist *tmp;
	bool needs_modeset = modeset;

	if (!video_is_awake(video) || !video_need_hotplug(video))
		return 0;

	log_debug("DRM hotplug for device %s", vdrm->name);

	res = drmModeGetResources(vdrm->fd);
	if (!res) {
		log_err("cannot retrieve drm resources");
		return -EACCES;
	}

	dlist_for_each_entry(disp, &video->displays, list)
	{
		disp->flags &= ~DISPLAY_AVAILABLE;
	}

	for (i = 0; i < res->count_connectors; ++i) {
		bool found = false;

		conn = drmModeGetConnector(vdrm->fd, res->connectors[i]);
		if (!conn)
			continue;
		if (conn->connection != DRM_MODE_CONNECTED || conn->count_modes == 0) {
			drmModeFreeConnector(conn);
			continue;
		}
		if (is_non_desktop(vdrm->fd, conn)) {
			log_debug("ignoring non-desktop connector %u", conn->connector_id);
			drmModeFreeConnector(conn);
			continue;
		}

		dlist_for_each_entry(disp, &video->displays, list)
		{
			ddrm = disp->data;

			if (ddrm->connector.id != res->connectors[i])
				continue;

			disp->flags |= DISPLAY_AVAILABLE;

			if (!display_is_online(disp)) {
				needs_modeset = true;
				found = true;
				break;
			}

			if (read_dpms) {
				dpms = drm_get_dpms(vdrm->fd, conn);
				if (dpms != disp->dpms) {
					log_debug("DPMS state for display %p changed", disp);
					drm_display_set_dpms(disp, disp->dpms);
				}
			}
			found = true;
			break;
		}

		if (!found) {
			needs_modeset = true;
			bind_display(video, res, conn);
		}
		drmModeFreeConnector(conn);
	}

	drmModeFreeResources(res);

	dlist_for_each_entry_safe(disp, tmp, &video->displays, list)
	{
		if (!(disp->flags & DISPLAY_AVAILABLE))
			display_unbind(disp);
	}
	if (dlist_empty(&video->displays)) {
		// If there are no display available, drop drm master
		drop_drm_master(vdrm);
		goto finish_hotplug;
	}

	if (needs_modeset) {
		ret = try_modeset(video);
		if (ret)
			return ret;
	}
	dlist_for_each_entry(disp, &video->displays, list)
	{
		display_ready(disp);
	}

finish_hotplug:
	video->flags &= ~VIDEO_HOTPLUG;
	return 0;
}

int drm_video_wake_up(struct video *video)
{
	int ret;
	struct drm_video *vdrm = video->data;

	ret = set_drm_master(vdrm);
	if (ret)
		return ret;

	video->flags |= VIDEO_AWAKE | VIDEO_HOTPLUG;
	ret = drm_video_hotplug(video, true, true);
	if (ret)
		drop_drm_master(vdrm);

	return ret;
}

void drm_video_sleep(struct video *video)
{
	struct drm_video *vdrm = video->data;
	struct display *disp;
	drmModeAtomicReq *req;

	if (!dlist_empty(&video->displays) && !vdrm->legacy) {
		dlist_for_each_entry(disp, &video->displays, list)
		{
			drm_display_wait_pflip(disp);
		}

		req = drmModeAtomicAlloc();
		if (req) {
			modeset_clear_cursor_and_overlays(req, vdrm->fd);
			if (drmModeAtomicCommit(vdrm->fd, req, 0, NULL) < 0)
				log_warn("cannot hide hardware cursor before VT switch");
			drmModeAtomicFree(req);
		}
	}

	drop_drm_master(vdrm);
}

int drm_video_poll(struct video *video)
{
	int ret;

	video->flags |= VIDEO_HOTPLUG;
	ret = drm_video_hotplug(video, false, false);
	/* If there are no display attached to this GPU, retry after a short time,
	 * This workaround an issue, when kmscon is started, and the transition from simpledrm
	 * to i915 occurs.
	 */
	if (ret || dlist_empty(&video->displays))
		drm_video_arm_vt_timer(video);
	return ret;
}

/* Waits for events on DRM fd for \mtimeout milliseconds and returns 0 if the
 * timeout expired, -ERR on errors and 1 if a page-flip event has been read.
 * \mtimeout is adjusted to the remaining time. */
int drm_video_wait_pflip(struct video *video, unsigned int *mtimeout)
{
	struct drm_video *vdrm = video->data;
	struct pollfd pfd = {0};
	int ret;
	uint64_t elapsed;

	shl_timer_start(vdrm->timer);

	pfd.fd = vdrm->fd;
	pfd.events = POLLIN;

	log_debug("waiting for pageflip on %s", vdrm->name);
	ret = poll(&pfd, 1, *mtimeout);

	elapsed = shl_timer_stop(vdrm->timer);
	*mtimeout = *mtimeout - (elapsed / 1000 + 1);

	if (ret < 0) {
		log_error("poll() failed on DRM %s fd (%d): %m", vdrm->name, errno);
		return -EFAULT;
	} else if (!ret) {
		log_warning("timeout waiting for page-flip on %s", vdrm->name);
		return 0;
	} else if ((pfd.revents & POLLIN)) {
		ret = drm_video_read_events(video);
		if (ret)
			return ret;

		ret = ev_eloop_register_idle_cb(video->eloop, do_pflips, video,
						EV_ONESHOT | EV_SINGLE);
		if (ret)
			return ret;

		return 1;
	} else {
		log_debug("poll() HUP/ERR on DRM fd (%d)", pfd.revents);
		return -EFAULT;
	}
}
