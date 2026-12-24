/*
 * uterm - Linux User-Space Terminal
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
#include <fcntl.h>
#include <libseat.h>
#include <linux/kd.h>
#include <linux/major.h>
#include <linux/vt.h>
#include <shl/dlist.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <termios.h>
#include <unistd.h>
#include "shl/eloop.h"
#include "shl/log.h"
#include "shl/misc.h"
#include "vt.h"
#include "vt_internal.h"
#include "vt_real.h"

#define LOG_SUBSYSTEM "libseat"

#define RETRY_NS 500000000

struct uterm_vt_libseat {
	struct uterm_vt base;

	struct libseat *libseat;
	struct ev_fd *libseat_efd;
	const char *backend;

	/* Set while we wait to get the seat back */
	struct ev_timer *retry_timer;

	/* The text console behind us, read while we don't have the seat */
	int console_fd;
	struct ev_fd *console_efd;
	struct termios console_attr;

	bool destroying;

	/* The following only if real VT are used */
	int tty_fd;
	int tty_num;
	int saved_kbmode;

	/* If using a VT but our VT is not active, wait for it to become active */
	bool wait_active;
};

static struct uterm_vt_libseat *to_libseat(struct uterm_vt *vt)
{
	return shl_offsetof(vt, struct uterm_vt_libseat, base);
}

static int seat_connect(struct uterm_vt_libseat *vt);

/*
 * Open the configured TTY. The fd is kept for the lifetime of the seat and
 * used by activate/deactivate to toggle KD_GRAPHICS and K_OFF.
 */
static int open_tty(struct uterm_vt_libseat *vt, const char *vt_path)
{
	int fd, ret;

	fd = vt_open_tty(vt_path, &vt->tty_num);
	if (fd < 0) {
		log_warning("cannot open VT %s: %m", vt_path);
		return -errno;
	}
	vt->tty_fd = fd;

	ret = ioctl(fd, KDGKBMODE, &vt->saved_kbmode);
	if (ret)
		vt->saved_kbmode = K_UNICODE;
	if (vt->saved_kbmode == K_OFF)
		vt->saved_kbmode = K_UNICODE;

	if (vt_get_active(vt->tty_fd) == vt->tty_num)
		return 0;

	/*
	 * Take control of VT switching so the kernel signals us with
	 * SIGUSR1/SIGUSR2 when our VT becomes active/inactive.
	 */
	if (vt_set_mode_sig(vt->tty_fd) < 0) {
		log_warning("cannot take control of VT %d switching (%d): %m; "
			    "falling back to eager activation",
			    vt->tty_num, errno);
		return 0;
	}

	log_debug("Our VT is not the current active VT, so waiting");
	vt->wait_active = true;
	return 0;
}

static void close_tty(struct uterm_vt_libseat *vt)
{
	if (vt->tty_fd < 0)
		return;

	if (vt->wait_active)
		vt_set_mode_auto(vt->tty_fd);

	ioctl(vt->tty_fd, KDSKBMODE, vt->saved_kbmode);
	ioctl(vt->tty_fd, KDSETMODE, KD_TEXT);
	close(vt->tty_fd);
	vt->tty_fd = -1;
}

static void console_event(struct ev_fd *fd, int mask, void *data)
{
	struct uterm_vt_libseat *vt = data;
	char buf[128];
	ssize_t len;

	len = read(vt->console_fd, buf, sizeof(buf));
	if (len > 0) {
		if (vt->base.cb.text)
			vt->base.cb.text(&vt->base, buf, len, vt->base.data);
	} else if (len == 0 || (errno != EAGAIN && errno != EINTR)) {
		ev_eloop_rm_fd(vt->console_efd);
		vt->console_efd = NULL;
	}
}

/*
 * Without the seat, the kernel sends the keys to the text console again. Pass
 * them to the program: Ctrl+C there would stop us, not the program.
 */
static void console_open(struct uterm_vt_libseat *vt)
{
	char path[32] = "/dev/tty";
	struct termios attr;
	int fd, mode;

	if (vt->console_fd >= 0)
		return;

	if (vt->tty_fd >= 0)
		snprintf(path, sizeof(path), "/dev/tty%d", vt->tty_num);

	fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0)
		return;

	/* A process in the background would get stopped */
	if (ioctl(fd, KDGETMODE, &mode) || tcgetattr(fd, &vt->console_attr) ||
	    (vt->tty_fd < 0 && tcgetpgrp(fd) != getpgrp()))
		goto err_close;

	if (ev_eloop_new_fd(vt->base.eloop, &vt->console_efd, fd, EV_READABLE, console_event, vt))
		goto err_close;

	attr = vt->console_attr;
	cfmakeraw(&attr);
	tcsetattr(fd, TCSANOW, &attr);
	vt->console_fd = fd;
	return;

err_close:
	close(fd);
}

static void console_close(struct uterm_vt_libseat *vt)
{
	if (vt->console_fd < 0)
		return;

	if (vt->console_efd)
		ev_eloop_rm_fd(vt->console_efd);
	vt->console_efd = NULL;
	tcsetattr(vt->console_fd, TCSAFLUSH, &vt->console_attr);
	close(vt->console_fd);
	vt->console_fd = -1;
}

/*
 * Set KD_GRAPHICS and K_OFF on our VT. Called when our session is enabled.
 *
 * Some libseat backends (elogind/logind) do not set K_OFF, so we
 * always do it ourselves. It's harmless if seatd already set it.
 */
static void tty_activate(struct uterm_vt_libseat *vt)
{
	if (vt->tty_fd < 0)
		return;

	log_debug("activating VT %d", vt->tty_num);
	ioctl(vt->tty_fd, KDSETMODE, KD_GRAPHICS);
	ioctl(vt->tty_fd, KDSKBMODE, K_OFF);
}

/*
 * Restore VT to text mode. Called when our session is disabled.
 */
static void tty_deactivate(struct uterm_vt_libseat *vt)
{
	if (vt->tty_fd < 0)
		return;

	log_debug("deactivating VT %d", vt->tty_num);
	ioctl(vt->tty_fd, KDSKBMODE, vt->saved_kbmode);
	ioctl(vt->tty_fd, KDSETMODE, KD_TEXT);
}

static void vt_sig_leave(struct ev_eloop *eloop, struct signalfd_siginfo *info, void *data);
/*
 * SIGUSR1: the kernel switched to our VT. Acknowledge the acquire event.
 * connect to libseat, and then callback that this VT is active.
 */
static void vt_sig_enter(struct ev_eloop *eloop, struct signalfd_siginfo *info, void *data)
{
	struct uterm_vt_libseat *vt = data;

	ioctl(vt->tty_fd, VT_RELDISP, VT_ACKACQ);

	ev_eloop_unregister_signal_cb(vt->base.eloop, SIGUSR1, vt_sig_enter, vt);
	ev_eloop_unregister_signal_cb(vt->base.eloop, SIGUSR2, vt_sig_leave, vt);

	if (!vt->wait_active)
		log_err("VT %d activated without waiting for it", vt->tty_num);

	vt->wait_active = false;
	vt_set_mode_auto(vt->tty_fd);

	seat_connect(vt);

	tty_activate(vt);
	vt_cb_activate(&vt->base);
}

/*
 * SIGUSR2: the kernel is about to switch away from our VT.
 * So wait for our VT to become active again
 */
static void vt_sig_leave(struct ev_eloop *eloop, struct signalfd_siginfo *info, void *data)
{
	struct uterm_vt_libseat *vt = data;

	if (vt->wait_active)
		log_warn("Leaving VT while waiting for it to become active");
	vt->wait_active = true;

	ioctl(vt->tty_fd, VT_RELDISP, 1);
}

static void vt_libseat_enable(struct libseat *libseat, void *data)
{
	struct uterm_vt_libseat *vt = data;

	log_debug("libseat: seat enabled");

	/* Do not activate the seat if this event fires during teardown */
	if (vt->destroying)
		return;

	/*
	 * If waiting for our current VT to activate, log a notice and return.
	 */
	if (vt->wait_active) {
		log_notice("seat enabled but VT %d is not foreground, staying in background",
			   vt->tty_num);
		return;
	}

	tty_activate(vt);
	vt_cb_activate(&vt->base);
}

static void vt_libseat_disable(struct libseat *libseat, void *data)
{
	struct uterm_vt_libseat *vt = data;

	log_debug("libseat: seat disabled");

	vt_cb_deactivate(&vt->base, false);
	tty_deactivate(vt);
	libseat_disable_seat(libseat);
}

static void vt_libseat_event(struct ev_fd *fd, int mask, void *data)
{
	struct uterm_vt_libseat *vt = data;

	if (libseat_dispatch(vt->libseat, 0) < 0)
		log_warning("libseat dispatch failed: %m");
}

static const struct libseat_seat_listener libseat_listener = {
	.enable_seat = vt_libseat_enable,
	.disable_seat = vt_libseat_disable,
};

/*
 * Like libseat_open_seat(), but always go back to the same backend. If the seat
 * is in use, libseat falls back to another one, which never gets enabled.
 */
static struct libseat *open_backend(struct uterm_vt_libseat *vt)
{
	static const char *const names[] = {"seatd", "logind", "builtin"};
	struct libseat *libseat = NULL;
	int err = ENOSYS;

	if (getenv("LIBSEAT_BACKEND"))
		return libseat_open_seat(&libseat_listener, vt);

	for (size_t i = 0; !libseat && i < sizeof(names) / sizeof(names[0]); i++) {
		if (vt->backend && vt->backend != names[i])
			continue;

		setenv("LIBSEAT_BACKEND", names[i], 1);
		libseat = libseat_open_seat(&libseat_listener, vt);
		if (libseat)
			vt->backend = names[i];
		else if (vt->backend)
			err = errno;
		unsetenv("LIBSEAT_BACKEND");
	}
	errno = err;
	return libseat;
}

static int seat_open(struct uterm_vt_libseat *vt)
{
	int ret;

	vt->libseat = open_backend(vt);
	if (!vt->libseat)
		return -errno;

	ret = ev_eloop_new_fd(vt->base.eloop, &vt->libseat_efd, libseat_get_fd(vt->libseat),
			      EV_READABLE, vt_libseat_event, vt);
	if (ret) {
		log_error("cannot register libseat fd with eloop: %d", ret);
		libseat_close_seat(vt->libseat);
		vt->libseat = NULL;
		return ret;
	}

	log_notice("libseat seat opened successfully");
	return 0;
}

static int seat_connect(struct uterm_vt_libseat *vt)
{
	int ret;

	if (vt->libseat)
		return 0;

	/*
	 * Open libseat. If another client is still being disabled (race
	 * between VT_WAITACTIVE and seatd processing the switch), retry
	 * briefly.
	 */
	for (int attempts = 0; attempts < 50; attempts++) {
		ret = seat_open(vt);
		if (ret != -EBUSY && ret != -EBADF)
			break;
		if (attempts == 0)
			log_info("seat busy, waiting for previous client to release...");
		usleep(100000);
	}
	if (ret)
		log_error("cannot open libseat: %s", strerror(-ret));
	return ret;
}

static void libseat_idle_activate(struct ev_eloop *eloop, void *unused, void *data)
{
	struct uterm_vt_libseat *vt = data;

	ev_eloop_unregister_idle_cb(eloop, libseat_idle_activate, vt, EV_NORMAL);
	vt_cb_activate(&vt->base);
}

static void vt_libseat_destroy(struct uterm_vt *base)
{
	struct uterm_vt_libseat *vt = to_libseat(base);

	vt->destroying = true;

	if (vt->wait_active) {
		ev_eloop_unregister_signal_cb(vt->base.eloop, SIGUSR1, vt_sig_enter, vt);
		ev_eloop_unregister_signal_cb(vt->base.eloop, SIGUSR2, vt_sig_leave, vt);
	}
	ev_eloop_unregister_idle_cb(vt->base.eloop, libseat_idle_activate, vt, EV_NORMAL);
	input_set_device_ops(vt->base.input, NULL, NULL, NULL);

	ev_eloop_rm_timer(vt->retry_timer);
	console_close(vt);
	close_tty(vt);
	if (vt->libseat_efd)
		ev_eloop_rm_fd(vt->libseat_efd);
	if (vt->libseat)
		libseat_close_seat(vt->libseat);
}

static int vt_libseat_activate(struct uterm_vt *base)
{
	struct uterm_vt_libseat *vt = to_libseat(base);
	int ret;

	/*
	 * If the current active VT is not our VT, just switch to it, the signal
	 * callback will do the rest
	 */
	if (vt->wait_active) {
		if (ioctl(vt->tty_fd, VT_ACTIVATE, vt->tty_num) < 0) {
			log_warning("cannot activate VT %d (%d): %m", vt->tty_num, errno);
			return -EFAULT;
		}
		return 0;
	}

	ret = seat_connect(vt);
	if (ret)
		return ret;

	tty_activate(vt);
	/* Deliver enable_seat if it was already queued while opening the seat. */
	if (libseat_dispatch(vt->libseat, 0) < 0)
		log_warning("libseat dispatch failed: %m");
	return 0;
}

static int vt_libseat_deactivate(struct uterm_vt *base)
{
	struct uterm_vt_libseat *vt = to_libseat(base);

	tty_deactivate(vt);
	return 0;
}

/* A seat has a single client: leave it to the program started from kmscon */
static void vt_libseat_release(struct uterm_vt *base)
{
	struct uterm_vt_libseat *vt = to_libseat(base);

	ev_eloop_rm_timer(vt->retry_timer);
	vt->retry_timer = NULL;
	if (!vt->libseat)
		return;

	vt->base.active = false;
	ev_eloop_rm_fd(vt->libseat_efd);
	vt->libseat_efd = NULL;
	libseat_close_seat(vt->libseat);
	vt->libseat = NULL;
	console_open(vt);
}

static int seat_reopen(struct uterm_vt_libseat *vt)
{
	int ret;

	/* Failing is expected, and can last as long as the program */
	libseat_set_log_level(LIBSEAT_LOG_LEVEL_SILENT);
	ret = seat_open(vt);
	libseat_set_log_level(LIBSEAT_LOG_LEVEL_INFO);
	if (ret)
		return ret;

	console_close(vt);
	if (libseat_dispatch(vt->libseat, 0) < 0)
		log_warning("libseat dispatch failed: %m");
	return 0;
}

static void retry_event(struct ev_timer *timer, uint64_t num, void *data)
{
	struct uterm_vt_libseat *vt = data;

	if (seat_reopen(vt))
		return;

	ev_eloop_rm_timer(vt->retry_timer);
	vt->retry_timer = NULL;
}

/* Returns -EINPROGRESS if the seat will be enabled later: with our VT, or when
 * the program leaves it */
static int vt_libseat_restore(struct uterm_vt *base)
{
	const struct itimerspec spec = {{0, RETRY_NS}, {0, RETRY_NS}};
	struct uterm_vt_libseat *vt = to_libseat(base);
	int ret;

	if (!vt->libseat && !vt->retry_timer) {
		ret = seat_reopen(vt);
		if (ret) {
			log_notice("cannot take the seat back yet (%s), waiting", strerror(-ret));
			ret = ev_eloop_new_timer(vt->base.eloop, &vt->retry_timer, &spec,
						 retry_event, vt);
			if (ret)
				return ret;
		}
	}
	return vt->base.active ? 0 : -EINPROGRESS;
}

static int vt_libseat_set_session(struct uterm_vt *base, const char *id)
{
	struct uterm_vt_libseat *vt = to_libseat(base);
	const char *backend = getenv("LIBSEAT_BACKEND");
	const char *current = getenv("XDG_SESSION_ID");

	if (!backend)
		backend = vt->backend;
	if (!backend || strcmp(backend, "logind"))
		return -EINVAL;
	if (current && !strcmp(current, id))
		return -EALREADY;

	return setenv("XDG_SESSION_ID", id, 1) ? -errno : 0;
}

static void vt_libseat_bell(struct uterm_vt *base)
{
	struct uterm_vt_libseat *vt = to_libseat(base);

	if (vt->tty_fd < 0)
		return;

	if (write(vt->tty_fd, "\a", 1) != 1)
		log_warning("cannot write bell to VT (%d): %m", vt->tty_num);
}

static unsigned int vt_libseat_get_num(struct uterm_vt *base)
{
	struct uterm_vt_libseat *vt = to_libseat(base);

	/* Without --vt, the number is only for the VT shortcuts */
	return vt->tty_fd < 0 ? 0 : vt->tty_num;
}

static const char *vt_libseat_get_name(struct uterm_vt *base)
{
	struct uterm_vt_libseat *vt = to_libseat(base);

	/* seatd serves a single seat named "seat0"; we may not be connected yet */
	if (!vt->libseat)
		return "seat0";

	return libseat_seat_name(vt->libseat);
}

/*
 * Open a device through the seat manager with a short retry loop. kmscon
 * processes udev device events faster than the seat manager finishes
 * claiming the devices (especially right after the seat is opened or on
 * hotplug), so a transient ENODEV/EACCES/EBUSY must not drop the device
 * for the lifetime of the process.
 */
static int open_device_retry(struct uterm_vt_libseat *vt, const char *node, int *fd_id)
{
	int fd;

	for (int attempts = 0; attempts < 20; attempts++) {
		*fd_id = libseat_open_device(vt->libseat, node, &fd);
		if (*fd_id >= 0) {
			return fd;
		}
		if (errno != ENODEV && errno != EACCES && errno != EBUSY)
			break;
		usleep(100000);
	}

	log_warning("cannot open device %s via libseat (%d): %m", node, errno);
	return -EFAULT;
}

static int vt_libseat_open_device(struct uterm_vt *base, const char *node, int *fd_id)
{
	struct uterm_vt_libseat *vt = to_libseat(base);

	log_debug("opening device %s via libseat", node);

	if (!vt->libseat) {
		log_warning("cannot open device %s: not connected to seat manager", node);
		return -ENODEV;
	}

	return open_device_retry(vt, node, fd_id);
}

static void vt_libseat_close_device(struct uterm_vt *base, int fd, int fd_id)
{
	struct uterm_vt_libseat *vt = to_libseat(base);

	log_debug("closing device %d via libseat", fd_id);

	if (vt->libseat)
		libseat_close_device(vt->libseat, fd_id);
	close(fd);
}

static const struct uterm_vt_ops vt_libseat_ops = {
	.destroy = vt_libseat_destroy,
	.activate = vt_libseat_activate,
	.deactivate = vt_libseat_deactivate,
	.release = vt_libseat_release,
	.restore = vt_libseat_restore,
	.set_session = vt_libseat_set_session,
	.bell = vt_libseat_bell,
	.get_num = vt_libseat_get_num,
	.get_name = vt_libseat_get_name,
	.open_device = vt_libseat_open_device,
	.close_device = vt_libseat_close_device,
};

static enum log_severity log_level(enum libseat_log_level level)
{
	switch (level) {
	default:
	case LIBSEAT_LOG_LEVEL_DEBUG:
		return LOG_DEBUG;
	case LIBSEAT_LOG_LEVEL_INFO:
		return LOG_INFO;
	case LIBSEAT_LOG_LEVEL_ERROR:
		return LOG_ERROR;
	}
}

static void log_libseat(enum libseat_log_level level, const char *fmt, va_list args)
{
	/* Not an error, open_backend() tries the next one */
	if (strstr(fmt, "failed to open seat"))
		level = LIBSEAT_LOG_LEVEL_INFO;
	log_submit(log_level(level), "libseat", fmt, args);
}

static void vt_libseat_input(struct input *input, struct input_key_event *ev, void *data)
{
	struct uterm_vt_libseat *vt = data;
	int id = 0;
	unsigned int mods = ev->mods;
	bool fbcon_compat = vt->base.fbcon_compat;
	uint32_t keysym;

	if (ev->handled || !vt->base.active || vt->base.hup)
		return;

	/* ignore caps lock */
	mods &= ~SHL_LOCK_MASK;
	keysym = ev->keysyms[0];

	if (keysym >= XKB_KEY_F1 && keysym <= XKB_KEY_F24) {
		if ((fbcon_compat && mods == SHL_ALT_MASK) ||
		    mods == (SHL_ALT_MASK | SHL_CONTROL_MASK)) {
			ev->handled = true;
			id = keysym - XKB_KEY_F1 + 1;
		}
	} else if (keysym == XKB_KEY_Left && fbcon_compat) {
		if ((mods == SHL_ALT_MASK || mods == SHL_LOGO_MASK)) {
			ev->handled = true;
			id = vt->tty_num - 1;
			if (id == 0)
				id = MAX_VT;
		}
	} else if (keysym == XKB_KEY_Right && fbcon_compat) {
		if ((mods == SHL_ALT_MASK || mods == SHL_LOGO_MASK)) {
			ev->handled = true;
			if (vt->tty_num >= MAX_VT)
				id = 1;
			else
				id = vt->tty_num + 1;
		}
	} else if (keysym >= XKB_KEY_XF86Switch_VT_1 && keysym <= XKB_KEY_XF86Switch_VT_12) {
		ev->handled = true;
		id = keysym - XKB_KEY_XF86Switch_VT_1 + 1;
	}

	if (id <= 0 || id == vt->tty_num || vt->wait_active)
		return;

	log_debug("switching to VT %d via libseat", id);
	vt_cb_deactivate(&vt->base, false);
	if (libseat_switch_session(vt->libseat, id) < 0) {
		log_warning("cannot switch to VT %d: %m", id);
		vt_cb_activate(&vt->base);
	}
}

static int vt_libseat_open(const char *node, int *fd_id, void *data)
{
	struct uterm_vt_libseat *vt = data;

	log_debug("opening device %s via libseat", node);

	if (!vt->libseat) {
		log_warning("cannot open device %s: not connected to seat manager", node);
		return -ENODEV;
	}

	return open_device_retry(vt, node, fd_id);
}

static void vt_libseat_close(int fd, int fd_id, void *data)
{
	struct uterm_vt_libseat *vt = data;

	log_debug("closing device %d via libseat", fd_id);

	if (vt->libseat)
		libseat_close_device(vt->libseat, fd_id);
	close(fd);
}

static int vt_register_signals(struct uterm_vt_libseat *vt)
{
	int ret;

	ret = ev_eloop_register_signal_cb(vt->base.eloop, SIGUSR1, vt_sig_enter, vt);
	if (ret)
		return ret;

	ret = ev_eloop_register_signal_cb(vt->base.eloop, SIGUSR2, vt_sig_leave, vt);
	if (ret)
		ev_eloop_unregister_signal_cb(vt->base.eloop, SIGUSR1, vt_sig_enter, vt);

	return ret;
}

struct uterm_vt *uterm_vt_libseat_new(struct ev_eloop *eloop, struct input *input,
				      const char *vt_name)
{
	struct uterm_vt_libseat *vt;
	const char *vtnr;
	int ret;

	vt = calloc(1, sizeof(*vt));
	if (!vt)
		return NULL;
	vt->base.eloop = eloop;
	vt->base.input = input;
	vt->base.ops = &vt_libseat_ops;
	vt->tty_fd = -1;
	vt->console_fd = -1;

	if (vt_name) {
		if (open_tty(vt, vt_name) < 0)
			goto err_free;

		if (vt->wait_active) {
			if (vt_register_signals(vt)) {
				log_warning("cannot register VT signal handlers"
					    "falling back to eager activation");
				vt->wait_active = false;
			}
		}
	} else {
		/* Set by pam_systemd or the login manager */
		vtnr = getenv("XDG_VTNR");
		if (vtnr)
			vt->tty_num = atoi(vtnr);
	}
	libseat_set_log_handler(log_libseat);
	libseat_set_log_level(LIBSEAT_LOG_LEVEL_INFO);

	input_set_device_ops(input, vt_libseat_open, vt_libseat_close, vt);

	ret = input_register_key_cb(input, vt_libseat_input, vt);
	if (ret)
		goto err_close_tty;

	if (!vt->wait_active) {
		ret = seat_connect(vt);
		if (ret)
			goto err_input;
		/* Wait for the seat to finish its initialization before calling
		 * the activate callback
		 */
		ev_eloop_register_idle_cb(vt->base.eloop, libseat_idle_activate, vt, EV_NORMAL);
	}

	return &vt->base;

err_input:
	input_unregister_key_cb(input, vt_libseat_input, vt);
err_close_tty:
	input_set_device_ops(input, NULL, NULL, NULL);
	close_tty(vt);
err_free:
	free(vt);
	return NULL;
}
