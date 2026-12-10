/*
 * Test of the configuration, through its C API.
 *
 * The configuration is implemented in Rust, and the C code reads struct
 * kmscon_conf directly. This test sets every field to a value that isn't
 * its default, and reads them all from C, to check that the C and Rust
 * layouts of the struct match.
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "config.h"

#define XKB_KEY_l 0x006c
#define XKB_KEY_x 0x0078
#define XKB_KEY_Up 0xff52
#define SHL_SHIFT_MASK (1 << 0)
#define SHL_CONTROL_MASK (1 << 2)
#define SHL_ALT_MASK (1 << 3)
#define SHL_LOGO_MASK (1 << 4)

static const char toml[] = "log-level = \"warning\"\n"
			   "libseat = true\n"
			   "[session]\n"
			   "max = 7\n"
			   "keyboard-control = true\n"
			   "[terminal]\n"
			   "term = \"xterm\"\n"
			   "login = [\"/bin/login\", \"-f\", \"root\"]\n"
			   "reset-env = false\n"
			   "scrollback = 1234\n"
			   "backspace-sends-delete = false\n"
			   "bell = true\n"
			   "blink = false\n"
			   "lock-timeout = 60\n"
			   "[issue]\n"
			   "show = false\n"
			   "path = [\"/etc/issue\", \"/run/issue.d\"]\n"
			   "[asciicast]\n"
			   "file = \"/tmp/a.cast\"\n"
			   "loop = true\n"
			   "[keyboard]\n"
			   "model = \"pc105\"\n"
			   "layout = \"fr\"\n"
			   "variant = \"azerty\"\n"
			   "options = \"compose:ralt\"\n"
			   "keymap = \"/etc/keymap\"\n"
			   "compose-file = \"/etc/Compose\"\n"
			   "repeat-delay = 333\n"
			   "repeat-interval = 44\n"
			   "[mouse]\n"
			   "enabled = false\n"
			   "natural-scrolling = true\n"
			   "swap-buttons = true\n"
			   "[keys]\n"
			   "fbcon-vt-switch = false\n"
			   "scroll-up = \"Alt+Up\"\n"
			   "scroll-down = \"Alt+x\"\n"
			   "page-up = \"Alt+x\"\n"
			   "page-down = \"Alt+x\"\n"
			   "zoom-in = \"Alt+x\"\n"
			   "zoom-out = \"Alt+x\"\n"
			   "session-next = \"Alt+x\"\n"
			   "session-prev = \"Alt+x\"\n"
			   "session-close = \"Alt+x\"\n"
			   "terminal-new = \"Alt+x\"\n"
			   "rotate-cw = \"Alt+x\"\n"
			   "rotate-ccw = \"Alt+x\"\n"
			   "reboot = [\"Ctrl+Alt+x\", \"Alt+x\"]\n"
			   "lock = \"Alt+x\"\n"
			   "[video]\n"
			   "drm = false\n"
			   "hwaccel = true\n"
			   "gpus = \"primary\"\n"
			   "keep-mode = true\n"
			   "multi-monitor = \"largest\"\n"
			   "dpms-timeout = 5\n"
			   "software-cursor = true\n"
			   "[[video.output]]\n"
			   "mode = \"640x480\"\n"
			   "[[video.output]]\n"
			   "gpu = \"pci-0000:0d:00.0\"\n"
			   "connector = \"HDMI-A-1\"\n"
			   "mode = \"1920x1080@60\"\n"
			   "[[video.output]]\n"
			   "connector = \"VGA-1\"\n"
			   "rotation = \"left\"\n"
			   "enabled = false\n"
			   "[font]\n"
			   "engine = \"freetype\"\n"
			   "name = \"Mono\"\n"
			   "size = 21\n"
			   "[palette]\n"
			   "name = \"custom\"\n"
			   "red = \"#010203\"\n"
			   "background = \"#fffefd\"\n"
			   "[seat.seat1.font]\n"
			   "size = 42\n";

static char dir[] = "/tmp/kmscon-test-conf-XXXXXX";
static char path[sizeof(dir) + 32];

static void write_config(void)
{
	FILE *f;

	assert(mkdtemp(dir));
	snprintf(path, sizeof(path), "%s/kmscon.toml", dir);
	f = fopen(path, "w");
	assert(f);
	assert(fputs(toml, f) >= 0);
	assert(fclose(f) == 0);
}

static void remove_config(void)
{
	assert(unlink(path) == 0);
	assert(rmdir(dir) == 0);
}

static void check_grab(const struct conf_grab *grab, unsigned int mods, uint32_t sym)
{
	assert(conf_grab_matches(grab, mods, 1, &sym));
	assert(!conf_grab_matches(grab, mods | SHL_SHIFT_MASK, 1, &sym));
}

static void check_main(struct kmscon_conf *conf)
{
	unsigned int width, height, rate;
	enum Orientation orientation;
	bool enabled;
	uint32_t sym;

	assert(!conf->exit && !conf->version && !conf->verbose);
	assert(!strcmp(conf->vt, "/dev/tty5"));
	assert(!conf->switchvt);
	assert(conf->oneshot);
	assert(conf->libseat);
	assert(conf->session_max == 7);
	assert(conf->session_control);
	assert(!strcmp(conf->term, "xterm"));
	assert(!strcmp(conf->argv[0], "/bin/login") && !strcmp(conf->argv[1], "-f") &&
	       !strcmp(conf->argv[2], "root") && !conf->argv[3]);
	assert(!conf->reset_env);
	assert(conf->sb_size == 1234);
	assert(!conf->backspace_delete);
	assert(conf->bell);
	assert(!conf->blink);
	assert(conf->lock_timeout == 60);
	assert(!conf->issue);
	assert(!strcmp(conf->issue_path, "/etc/issue:/run/issue.d"));
	assert(!strcmp(conf->asciicast, "/tmp/a.cast"));
	assert(conf->asciicast_loop);
	assert(!strcmp(conf->xkb_model, "pc105"));
	assert(!strcmp(conf->xkb_layout, "fr"));
	assert(!strcmp(conf->xkb_variant, "azerty"));
	assert(!strcmp(conf->xkb_options, "compose:ralt"));
	assert(!strcmp(conf->xkb_keymap, "/etc/keymap"));
	assert(!strcmp(conf->xkb_compose_file, "/etc/Compose"));
	assert(conf->xkb_repeat_delay == 333);
	assert(conf->xkb_repeat_rate == 44);
	assert(!conf->mouse);
	assert(conf->natural_scrolling);
	assert(conf->swap_buttons);
	assert(!conf->fbcon_compat);
	check_grab(conf->grab_scroll_up, SHL_ALT_MASK, XKB_KEY_Up);
	check_grab(conf->grab_scroll_down, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_page_up, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_page_down, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_zoom_in, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_zoom_out, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_session_next, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_session_prev, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_session_close, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_terminal_new, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_rotate_cw, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_rotate_ccw, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_reboot, SHL_CONTROL_MASK | SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_reboot, SHL_ALT_MASK, XKB_KEY_x);
	check_grab(conf->grab_lock, SHL_ALT_MASK, XKB_KEY_x);
	sym = XKB_KEY_l;
	assert(!conf_grab_matches(conf->grab_lock, SHL_LOGO_MASK, 1, &sym));
	assert(!conf_grab_matches(NULL, SHL_ALT_MASK, 1, &sym));
	assert(!conf->drm);
	assert(conf->hwaccel);
	assert(conf->gpus == KMSCON_GPU_PRIMARY);
	assert(conf->use_original_mode);
	assert(!strcmp(conf->multi_monitor, "largest"));
	assert(conf->dpms_timeout == 5);
	assert(conf->soft_cursor);
	assert(!strcmp(conf->font_engine, "freetype"));
	assert(!strcmp(conf->font_name, "Mono"));
	assert(conf->font_size == 21);
	assert(!strcmp(conf->palette, "custom"));
	assert(conf->custom_palette[TSM_COLOR_BLACK][0] == 0);
	assert(conf->custom_palette[TSM_COLOR_RED][0] == 1 &&
	       conf->custom_palette[TSM_COLOR_RED][1] == 2 &&
	       conf->custom_palette[TSM_COLOR_RED][2] == 3);
	assert(conf->custom_palette[TSM_COLOR_BACKGROUND][0] == 0xff &&
	       conf->custom_palette[TSM_COLOR_BACKGROUND][1] == 0xfe &&
	       conf->custom_palette[TSM_COLOR_BACKGROUND][2] == 0xfd);

	assert(config_get_mode(conf, "pci-0000:0d:00.0", "HDMI-A-1", &width, &height, &rate));
	assert(width == 1920 && height == 1080 && rate == 60);
	assert(config_get_mode(conf, "pci-0000:0d:00.0", "DP-1", &width, &height, &rate));
	assert(width == 640 && height == 480 && rate == 0);

	config_get_screen(conf, "pci-0000:0d:00.0", "VGA-1", &orientation, &enabled);
	assert(orientation == OR_LEFT && !enabled);
	config_get_screen(conf, "pci-0000:0d:00.0", "HDMI-A-1", &orientation, &enabled);
	assert(orientation == OR_NORMAL && enabled);
}

static void test_main_and_seat(void)
{
	char *argv[] = {"kmscon", "-c", path, "--vt=5", "--no-switchvt", "--oneshot", NULL};
	struct kmscon_conf *main_conf, *conf;

	main_conf = kmscon_conf_load_main(6, argv, "/nonexistent", "kmscon");
	assert(main_conf);
	check_main(main_conf);

	conf = kmscon_conf_load_seat(main_conf, "seat1", 0);
	assert(conf && conf != main_conf);
	/* The seat configuration doesn't depend on the main one */
	kmscon_conf_free(main_conf);
	assert(conf->font_size == 42);
	assert(!strcmp(conf->vt, "/dev/tty5"));
	assert(!strcmp(conf->xkb_layout, "fr"));
	kmscon_conf_free(conf);
}

static void test_defaults(void)
{
	char *argv[] = {"kmscon", NULL};
	struct kmscon_conf *conf;
	unsigned int width, height, rate;
	uint32_t sym = XKB_KEY_l;

	assert(!kmscon_conf_load_main(1, argv, NULL, "kmscon"));
	conf = kmscon_conf_load_main(1, argv, "/nonexistent", "kmscon");
	assert(conf);
	assert(!conf->vt && conf->switchvt && !conf->oneshot);
	assert(!strcmp(conf->term, "kmscon"));
	assert(!strcmp(conf->argv[0], "/bin/login") && !strcmp(conf->argv[1], "-p") &&
	       !conf->argv[2]);
	assert(conf->sb_size == 1000 && conf->issue && !conf->issue_path);
	assert(!conf->xkb_layout && conf->xkb_repeat_delay == 250 && conf->xkb_repeat_rate == 50);
	assert(conf->drm && !conf->hwaccel && conf->gpus == KMSCON_GPU_ALL);
	assert(!strcmp(conf->multi_monitor, "scaled"));
	assert(!conf->font_engine && !strcmp(conf->font_name, "monospace") && !conf->font_size);
	assert(!conf->palette);
	assert(conf_grab_matches(conf->grab_lock, SHL_LOGO_MASK, 1, &sym));
	assert(!conf_grab_matches(conf->grab_reboot, SHL_LOGO_MASK, 1, &sym));
	assert(!config_get_mode(conf, "gpu", "HDMI-A-1", &width, &height, &rate));
	kmscon_conf_free(conf);
	kmscon_conf_free(NULL);
}

int main(void)
{
	write_config();
	test_main_and_seat();
	test_defaults();
	remove_config();
	return 0;
}
