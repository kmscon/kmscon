/*
 * kmscon - KMS Console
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

#include <errno.h>
#include <paths.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include "config.h"
#include "dbus.h"
#include "render/render.h"
#include "seat.h"
#include "shl/eloop.h"
#include "shl/githead.h"
#include "shl/log.h"
#include "shl/module.h"
#include "video/video.h"

#define LOG_SUBSYSTEM "kmscon"

struct kmscon_app {
	struct conf_ctx *conf_ctx;
	struct kmscon_conf_t *conf;

	struct ev_eloop *eloop;

	struct conf_ctx *seat_ctx;
	struct kmscon_conf_t *seat_conf;
	struct kmscon_seat *seat;
	struct kmscon_dbus *dbus;
};

static int setup_seat(struct kmscon_app *app)
{
	int ret;

	ret = kmscon_seat_new(&app->seat, app->conf_ctx, app->conf, app->eloop, app->dbus);
	if (ret) {
		log_error("cannot create seat object: %d", ret);
		return ret;
	}
	app->seat_ctx = kmscon_seat_get_conf(app->seat);
	app->seat_conf = conf_ctx_get_mem(app->seat_ctx);

	return kmscon_seat_startup(app->seat);
}

static void destroy_seat(struct kmscon_app *app)
{
	kmscon_seat_free(app->seat);
	app->seat = NULL;
}

static void app_sig_generic(struct ev_eloop *eloop, struct signalfd_siginfo *info, void *data)
{
	struct kmscon_app *app = data;

	log_info("terminating due to caught signal %d", info->ssi_signo);
	ev_eloop_exit(app->eloop);
}

static void app_sig_ignore(struct ev_eloop *eloop, struct signalfd_siginfo *info, void *data) {}

static void destroy_app(struct kmscon_app *app)
{
	ev_eloop_unregister_signal_cb(app->eloop, SIGPIPE, app_sig_ignore, app);
	ev_eloop_unregister_signal_cb(app->eloop, SIGINT, app_sig_generic, app);
	ev_eloop_unregister_signal_cb(app->eloop, SIGTERM, app_sig_generic, app);
	kmscon_dbus_free(app->dbus);
	ev_eloop_unref(app->eloop);
}

static void update_xkb_layout(const char *model, const char *layout, const char *variant,
			      const char *options, void *data)
{
	struct kmscon_app *app = data;

	log_debug("updating xkb layout: %s, %s, %s, %s", model, layout, variant, options);
	if (kmscon_seat_update_xkb_layout(app->seat, model, layout, variant, options))
		log_error("cannot update xkb layout");
}

static void listen_to_dbus_locale1(struct kmscon_app *app)
{
	int ret;

	if (app->conf->xkb_keymap || app->conf->xkb_model || app->conf->xkb_layout ||
	    app->conf->xkb_variant || app->conf->xkb_options)
		return;

	ret = kmscon_dbus_listen_locale1(app->dbus, update_xkb_layout, app);
	if (ret)
		log_warning("cannot listen to locale1: %d", ret);
}

static void session_lock(pid_t leader, bool lock, void *data)
{
	struct kmscon_app *app = data;

	kmscon_seat_lock_session(app->seat, leader, lock);
}

static int setup_app(struct kmscon_app *app)
{
	int ret;

	ret = ev_eloop_new(&app->eloop);
	if (ret) {
		log_error("cannot create eloop object: %d", ret);
		goto err_app;
	}

	ret = ev_eloop_register_signal_cb(app->eloop, SIGTERM, app_sig_generic, app);
	if (ret) {
		log_error("cannot register SIGTERM signal handler: %d", ret);
		goto err_app;
	}

	ret = ev_eloop_register_signal_cb(app->eloop, SIGINT, app_sig_generic, app);
	if (ret) {
		log_error("cannot register SIGINT signal handler: %d", ret);
		goto err_app;
	}

	ret = ev_eloop_register_signal_cb(app->eloop, SIGPIPE, app_sig_ignore, app);
	if (ret) {
		log_error("cannot register SIGPIPE signal handler: %d", ret);
		goto err_app;
	}

	app->dbus = kmscon_dbus_new(app->eloop);
	if (app->dbus) {
		kmscon_dbus_set_xkb_env_from_locale1(app->dbus);
		listen_to_dbus_locale1(app);
		ret = kmscon_dbus_listen_logind(app->dbus, session_lock, app);
		if (ret)
			log_warning("cannot listen to logind: %d", ret);
	}
	return 0;

err_app:
	destroy_app(app);
	return ret;
}

static void print_version(bool verbose)
{
	printf("kmscon version %s\n", shl_git_head);
	if (!verbose)
		return;

	printf("Compiled: %s %s\n", __DATE__, __TIME__);
	printf("Build options:\n");
#ifdef BUILD_ENABLE_VIDEO_DRM2D
	printf("  - DRM 2D support: enabled\n");
#else
	printf("  - DRM 2D support: disabled\n");
#endif
#ifdef BUILD_ENABLE_VIDEO_DRM3D
	printf("  - DRM 3D support: enabled\n");
#else
	printf("  - DRM 3D support: disabled\n");
#endif
#ifdef BUILD_ENABLE_VIDEO_FBDEV
	printf("  - FBDEV support: enabled\n");
#else
	printf("  - FBDEV support: disabled\n");
#endif
#ifdef BUILD_ENABLE_FONT_PANGO
	printf("  - Pango font support: enabled\n");
#else
	printf("  - Pango font support: disabled\n");
#endif
}

int main(int argc, char **argv)
{
	int ret;
	struct conf_ctx *conf_ctx;
	struct kmscon_conf_t *conf;
	struct kmscon_app app = {0};

	ret = kmscon_conf_new(&conf_ctx);
	if (ret) {
		log_error("cannot create configuration: %d", ret);
		goto err_out;
	}
	conf = conf_ctx_get_mem(conf_ctx);

	ret = kmscon_conf_load_main(conf_ctx, argc, argv, BUILD_CONFIG_DIR "/kmscon.toml",
				    BUILD_DEFAULT_TERM);
	if (ret)
		log_error("cannot load configuration: %d", ret);

	if (conf->exit) {
		if (conf->version)
			print_version(conf->verbose);
		kmscon_conf_free(conf_ctx);
		return 0;
	}
	log_print_init("kmscon");

	kmscon_load_modules();
	kmscon_font_register(&kmscon_font_8x16_ops);
	render_register(&render_bbulk_ops);
	video_register_drm2d();
	video_register_fbdev();

	app.conf_ctx = conf_ctx;
	app.conf = conf;

	ret = setup_app(&app);
	if (ret)
		goto err_unload;

	ret = setup_seat(&app);
	if (ret)
		goto err_unload_app;

	ev_eloop_run(app.eloop, -1);

	ret = 0;
	/* if config->switchvt is set, kmscon needs to switch back
	 * to the previous VT, and wait 100ms to acknowledge SIGUSR2
	 */
	if (kmscon_seat_exit(app.seat) == -EINPROGRESS)
		ev_eloop_run(app.eloop, 100);

	destroy_seat(&app);
err_unload_app:
	destroy_app(&app);
err_unload:
	render_unregister(&render_bbulk_ops);
	kmscon_font_unregister(kmscon_font_8x16_ops.name);
	kmscon_unload_modules();
	kmscon_conf_free(conf_ctx);
err_out:
	if (ret)
		log_err("cannot initialize kmscon, errno %d: %s", ret, strerror(-ret));
	log_info("exiting");
	return -ret;
}
