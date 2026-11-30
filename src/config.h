/*
 * Main App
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

/*
 * The kmscon configuration, from the command line and kmscon.toml.
 *
 * Implemented in Rust, in src/config/. The layout of struct kmscon_conf
 * must match the one in src/config/ffi.rs. The configuration owns all the
 * memory it points to: don't free or change it, except the bool and integer
 * fields.
 */

#ifndef KMSCON_CONFIG_H
#define KMSCON_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "render/render.h"
#include "tsm.h"

enum kmscon_conf_gpu_selection {
	KMSCON_GPU_ALL,
	KMSCON_GPU_AUX,
	KMSCON_GPU_PRIMARY,
};

/* keyboard shortcuts, see conf_grab_matches() */
struct conf_grab;
/* the [[video.output]] settings, see config_get_mode() and config_get_screen() */
struct kmscon_conf_outputs;
struct kmscon_conf {
	/* --help or --version: exit after parsing the command line */
	bool exit;
	/* --version: print the version */
	bool version;
	/* --verbose, or a log level of info or debug */
	bool verbose;

	/* Command line only */
	/* VT to run on, NULL for auto */
	char *vt;
	/* switch to the VT at startup */
	bool switchvt;
	/* exit kmscon when the login process exits */
	bool oneshot;

	/* use libseat */
	bool libseat;

	/* [session] */
	unsigned int session_max;
	bool session_control;

	/* [terminal] */
	char *term;
	/* login process and its arguments, NULL-terminated */
	char **argv;
	bool reset_env;
	unsigned int sb_size;
	bool backspace_delete;
	bool bell;
	bool blink;
	unsigned int lock_timeout;

	/* [issue] */
	bool issue;
	/* colon-separated search path, NULL for the default one */
	char *issue_path;

	/* [asciicast] */
	char *asciicast;
	bool asciicast_loop;

	/* [keyboard], NULL if not set */
	char *xkb_model;
	char *xkb_layout;
	char *xkb_variant;
	char *xkb_options;
	char *xkb_keymap;
	char *xkb_compose_file;
	unsigned int xkb_repeat_delay;
	unsigned int xkb_repeat_rate;

	/* [mouse] */
	bool mouse;
	bool natural_scrolling;
	bool swap_buttons;

	/* [keys] */
	bool fbcon_compat;
	const struct conf_grab *grab_scroll_up;
	const struct conf_grab *grab_scroll_down;
	const struct conf_grab *grab_page_up;
	const struct conf_grab *grab_page_down;
	const struct conf_grab *grab_zoom_in;
	const struct conf_grab *grab_zoom_out;
	const struct conf_grab *grab_session_next;
	const struct conf_grab *grab_session_prev;
	const struct conf_grab *grab_session_close;
	const struct conf_grab *grab_terminal_new;
	const struct conf_grab *grab_rotate_cw;
	const struct conf_grab *grab_rotate_ccw;
	const struct conf_grab *grab_reboot;
	const struct conf_grab *grab_lock;

	/* [video] */
	bool drm;
	bool hwaccel;
	/* enum kmscon_conf_gpu_selection */
	unsigned int gpus;
	bool use_original_mode;
	/* "scaled", "largest" or "clone" */
	char *multi_monitor;
	unsigned int dpms_timeout;
	bool soft_cursor;
	const struct kmscon_conf_outputs *outputs;

	/* [font] */
	/* NULL for the first engine available */
	char *font_engine;
	char *font_name;
	unsigned int font_size;

	/* [palette] */
	/* palette name, "custom" for custom_palette, NULL for the default one */
	char *palette;
	uint8_t custom_palette[TSM_COLOR_NUM][3];
};

/*
 * Parses the command line, and reads the configuration file, given by --config
 * or @config_file by default. @term is the default TERM. Returns the main
 * configuration, or NULL if an argument is NULL. The errors in the file are
 * logged and ignored. conf->exit is set for --help and --version.
 */
struct kmscon_conf *kmscon_conf_load_main(int argc, char **argv, const char *config_file,
					  const char *term);
/*
 * Returns the configuration of the seat @seat, running on the VT number @vt,
 * or 0 for a seat without VT: @main, with the [vt.<vt>] tables on a VT, or
 * the [seat.<seat>] tables otherwise. Returns NULL if an argument is NULL. It
 * doesn't depend on @main after it returns.
 */
struct kmscon_conf *kmscon_conf_load_seat(const struct kmscon_conf *main, const char *seat,
					  unsigned int vt);
/* Frees a configuration. @conf can be NULL. */
void kmscon_conf_free(struct kmscon_conf *conf);

/*
 * Returns true if the key press matches one of the shortcuts of @grab. @grab
 * can be NULL.
 */
bool conf_grab_matches(const struct conf_grab *grab, unsigned int ev_mods, unsigned int ev_num_syms,
		       const uint32_t *ev_syms);

bool config_get_mode(struct kmscon_conf *conf, const char *gpu, const char *connector,
		     unsigned int *width, unsigned int *height, unsigned int *rate);
void config_get_screen(struct kmscon_conf *conf, const char *gpu, const char *connector,
		       enum Orientation *orientation, bool *enabled);

#endif /* KMSCON_CONFIG_H */
