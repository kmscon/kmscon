// SPDX-License-Identifier: MIT
//
// kmscon - Configuration, C bindings
//
// struct conf_ctx owns a Config, and its C view, struct kmscon_conf_t, which
// points into the Config and into C strings owned by the conf_ctx. The C view
// is rebuilt when a configuration is loaded, and stays valid until the next
// load or kmscon_conf_free().

use std::ffi::{CStr, CString, c_char, c_int, c_uint};
use std::path::Path;
use std::{fs, io, ptr, slice};

use super::cli::{Cli, help};
use super::file::Document;
use super::{Config, Grab, TSM_COLOR_NUM};
use crate::shl::log::{self, Severity, log_info, log_warn};

const LOG_SUBSYSTEM: &str = "config";
const EINVAL: c_int = 22;

/// struct kmscon_conf_t, see config.h. The fields must be in the same order.
#[allow(non_camel_case_types)]
#[repr(C)]
pub struct kmscon_conf_t {
    exit: bool,
    version: bool,
    verbose: bool,

    vt: *mut c_char,
    switchvt: bool,
    oneshot: bool,

    libseat: bool,

    session_max: c_uint,
    session_control: bool,

    term: *mut c_char,
    argv: *mut *mut c_char,
    reset_env: bool,
    sb_size: c_uint,
    backspace_delete: bool,
    bell: bool,
    blink: bool,
    lock_timeout: c_uint,

    issue: bool,
    issue_path: *mut c_char,

    asciicast: *mut c_char,
    asciicast_loop: bool,

    xkb_model: *mut c_char,
    xkb_layout: *mut c_char,
    xkb_variant: *mut c_char,
    xkb_options: *mut c_char,
    xkb_keymap: *mut c_char,
    xkb_compose_file: *mut c_char,
    xkb_repeat_delay: c_uint,
    xkb_repeat_rate: c_uint,

    mouse: bool,
    natural_scrolling: bool,

    fbcon_compat: bool,
    grab_scroll_up: *const Grab,
    grab_scroll_down: *const Grab,
    grab_page_up: *const Grab,
    grab_page_down: *const Grab,
    grab_zoom_in: *const Grab,
    grab_zoom_out: *const Grab,
    grab_session_next: *const Grab,
    grab_session_prev: *const Grab,
    grab_session_close: *const Grab,
    grab_terminal_new: *const Grab,
    grab_rotate_cw: *const Grab,
    grab_rotate_ccw: *const Grab,
    grab_reboot: *const Grab,
    grab_lock: *const Grab,

    drm: bool,
    hwaccel: bool,
    gpus: c_uint,
    use_original_mode: bool,
    multi_monitor: *mut c_char,
    dpms_timeout: c_uint,
    soft_cursor: bool,
    /// struct kmscon_conf_outputs, the Config of the conf_ctx
    outputs: *const Config,

    font_engine: *mut c_char,
    font_name: *mut c_char,
    font_size: c_uint,

    palette: *mut c_char,
    custom_palette: [[u8; 3]; TSM_COLOR_NUM],
}

/// struct conf_ctx
#[allow(non_camel_case_types)]
pub struct conf_ctx {
    conf: kmscon_conf_t,
    config: Config,
    /// The C strings the C view points to
    strings: Vec<CString>,
    /// The login argv, NULL-terminated, pointing into strings
    argv: Vec<*mut c_char>,

    // What the seat configurations need
    cli: Cli,
    config_dir: String,
    term: String,
    /// The path and content of kmscon.toml, if it's valid
    file: Option<(String, String)>,
}

impl conf_ctx {
    fn new() -> Box<conf_ctx> {
        // SAFETY: kmscon_conf_t is valid zeroed: false, 0 and NULL
        let conf = unsafe { std::mem::zeroed() };
        let mut ctx = Box::new(conf_ctx {
            conf,
            config: Config::default(),
            strings: Vec::new(),
            argv: Vec::new(),
            cli: Cli::default(),
            config_dir: String::new(),
            term: super::DEFAULT_TERM.into(),
            file: None,
        });
        ctx.build();
        ctx
    }

    fn string(&mut self, s: &str) -> *mut c_char {
        // The strings from kmscon.toml are checked for NUL, and the ones from
        // the command line are C strings
        let s = CString::new(s).unwrap_or_default();
        let p = s.as_ptr().cast_mut();
        self.strings.push(s);
        p
    }

    fn opt_string(&mut self, s: Option<&str>) -> *mut c_char {
        s.map_or(ptr::null_mut(), |s| self.string(s))
    }

    /// Rebuilds the C view of the config
    fn build(&mut self) {
        let c = self.config.clone();
        self.strings.clear();

        let mut argv: Vec<*mut c_char> = c.login.iter().map(|arg| self.string(arg)).collect();
        argv.push(ptr::null_mut());
        self.argv = argv;

        let conf = kmscon_conf_t {
            exit: self.conf.exit,
            version: self.conf.version,
            verbose: c.log_level >= Severity::Info,
            vt: self.opt_string(c.vt.as_deref()),
            switchvt: c.switchvt,
            oneshot: c.oneshot,
            libseat: c.libseat,
            session_max: c.session_max,
            session_control: c.session_keyboard_control,
            term: self.string(&c.term),
            argv: self.argv.as_mut_ptr(),
            reset_env: c.reset_env,
            sb_size: c.scrollback,
            backspace_delete: c.backspace_sends_delete,
            bell: c.bell,
            blink: c.blink,
            lock_timeout: c.lock_timeout,
            issue: c.issue,
            issue_path: self.opt_string(c.issue_path.map(|p| p.join(":")).as_deref()),
            asciicast: self.opt_string(c.asciicast.as_deref()),
            asciicast_loop: c.asciicast_loop,
            xkb_model: self.opt_string(c.xkb_model.as_deref()),
            xkb_layout: self.opt_string(c.xkb_layout.as_deref()),
            xkb_variant: self.opt_string(c.xkb_variant.as_deref()),
            xkb_options: self.opt_string(c.xkb_options.as_deref()),
            xkb_keymap: self.opt_string(c.xkb_keymap.as_deref()),
            xkb_compose_file: self.opt_string(c.xkb_compose_file.as_deref()),
            xkb_repeat_delay: c.repeat_delay,
            xkb_repeat_rate: c.repeat_interval,
            mouse: c.mouse,
            natural_scrolling: c.natural_scrolling,
            fbcon_compat: c.fbcon_vt_switch,
            grab_scroll_up: &self.config.keys.scroll_up,
            grab_scroll_down: &self.config.keys.scroll_down,
            grab_page_up: &self.config.keys.page_up,
            grab_page_down: &self.config.keys.page_down,
            grab_zoom_in: &self.config.keys.zoom_in,
            grab_zoom_out: &self.config.keys.zoom_out,
            grab_session_next: &self.config.keys.session_next,
            grab_session_prev: &self.config.keys.session_prev,
            grab_session_close: &self.config.keys.session_close,
            grab_terminal_new: &self.config.keys.terminal_new,
            grab_rotate_cw: &self.config.keys.rotate_cw,
            grab_rotate_ccw: &self.config.keys.rotate_ccw,
            grab_reboot: &self.config.keys.reboot,
            grab_lock: &self.config.keys.lock,
            drm: c.drm,
            hwaccel: c.hwaccel,
            gpus: c.gpus as c_uint,
            use_original_mode: c.keep_mode,
            multi_monitor: self.string(&c.multi_monitor),
            dpms_timeout: c.dpms_timeout,
            soft_cursor: c.software_cursor,
            outputs: &self.config,
            font_engine: self.opt_string(c.font_engine.as_deref()),
            font_name: self.string(&c.font_name),
            font_size: c.font_size,
            palette: self.opt_string(c.palette.as_deref()),
            custom_palette: c.custom_palette,
        };
        self.conf = conf;
    }

    /// Loads the main configuration, from the command line and kmscon.toml
    fn load_main(&mut self, args: &[String], config_file: &str, term: &str) {
        let cli = Cli::parse(args, |w| log_warn!("{w}"));
        self.conf.exit = cli.help || cli.version;
        self.conf.version = cli.version;
        if cli.help {
            print!("{}", help(config_file));
        }
        if self.conf.exit {
            self.config.log_level = cli.log_level().unwrap_or(Severity::Notice);
            self.build();
            return;
        }

        // Set the log level of the command line first, to get the debug
        // messages while reading kmscon.toml
        if let Some(level) = cli.log_level() {
            log::set_level(level);
        }

        let path = cli.config.clone().unwrap_or_else(|| config_file.to_owned());
        // The old configuration files were in the same directory
        let dir = Path::new(&path).parent().unwrap_or(Path::new("")).to_string_lossy().into_owned();
        warn_obsolete(&Path::new(&dir).join("kmscon.conf"));

        let mut config = Config { term: term.to_owned(), ..Config::default() };
        self.file = None;
        match read_config(&path) {
            Ok(src) => {
                match Document::parse(&path, &src) {
                    Ok(doc) => {
                        doc.apply(&mut config, true);
                        // Report the errors of the seat tables now, once
                        for seat in doc.seats() {
                            doc.apply_seat(&mut config.clone(), &seat, true);
                        }
                        drop(doc);
                        self.file = Some((path, src));
                    }
                    Err(err) => log_warn!("{err}, the config file is ignored"),
                }
            }
            // Only the default file is optional
            Err(err) if err.kind() == io::ErrorKind::NotFound && cli.config.is_none() => {
                log_info!("no config file {path}")
            }
            Err(err) => log_warn!("cannot read config file {path}: {err}"),
        }

        cli.apply(&mut config);
        log::set_level(config.log_level);

        self.config = config;
        self.cli = cli;
        self.config_dir = dir;
        self.term = term.to_owned();
        self.build();
    }

    /// Loads the configuration of @seat: the main one, with the [seat.<seat>]
    /// tables of kmscon.toml.
    fn load_seat(&mut self, main: &conf_ctx, seat: &str) {
        log::log_debug!("loading the configuration of seat {seat}");
        warn_obsolete(&Path::new(&main.config_dir).join(format!("{seat}.seat.conf")));

        let mut config = Config { term: main.term.clone(), ..Config::default() };
        if let Some((path, src)) = &main.file
            && let Ok(doc) = Document::parse(path, src)
        {
            // The errors are already reported by load_main()
            doc.apply(&mut config, false);
            doc.apply_seat(&mut config, seat, false);
        }
        main.cli.apply(&mut config);

        self.config = config;
        self.cli = main.cli.clone();
        self.config_dir = main.config_dir.clone();
        self.term = main.term.clone();
        self.file = main.file.clone();
        self.build();
    }
}

/// Warns that a config file of the old format is ignored
/// Reads the configuration file. Invalid UTF-8 is replaced, so that a stray
/// byte, in a comment for example, doesn't discard the whole file.
fn read_config(path: &str) -> io::Result<String> {
    let bytes = fs::read(path)?;
    log_info!("reading config file {path}");
    match String::from_utf8(bytes) {
        Ok(src) => Ok(src),
        Err(err) => {
            let bytes = err.as_bytes();
            let line = bytes[..err.utf8_error().valid_up_to()].iter().filter(|&&c| c == b'\n').count() + 1;
            log_warn!("{path}:{line}: invalid UTF-8, replaced with U+FFFD");
            Ok(String::from_utf8_lossy(bytes).into_owned())
        }
    }
}

fn warn_obsolete(path: &Path) {
    if path.exists() {
        log_warn!("{} is no longer read, the configuration is now in kmscon.toml, see kmscon.toml(5)", path.display());
    }
}

/// # Safety
///
/// @s must be NULL or a valid C string
unsafe fn str_arg<'a>(s: *const c_char) -> Option<std::borrow::Cow<'a, str>> {
    (!s.is_null()).then(|| unsafe { CStr::from_ptr(s) }.to_string_lossy())
}

/// # Safety
///
/// @out must be valid for writes
#[unsafe(no_mangle)]
pub unsafe extern "C" fn kmscon_conf_new(out: *mut *mut conf_ctx) -> c_int {
    if out.is_null() {
        return -EINVAL;
    }
    unsafe { *out = Box::into_raw(conf_ctx::new()) };
    0
}

/// # Safety
///
/// @ctx must be NULL or returned by kmscon_conf_new(), and not already freed
#[unsafe(no_mangle)]
pub unsafe extern "C" fn kmscon_conf_free(ctx: *mut conf_ctx) {
    if !ctx.is_null() {
        drop(unsafe { Box::from_raw(ctx) });
    }
}

/// # Safety
///
/// @ctx must be NULL or a valid configuration
#[unsafe(no_mangle)]
pub unsafe extern "C" fn conf_ctx_get_mem(ctx: *mut conf_ctx) -> *mut kmscon_conf_t {
    unsafe { ctx.as_mut() }.map_or(ptr::null_mut(), |ctx| &mut ctx.conf)
}

/// # Safety
///
/// @ctx must be a valid configuration, @argv must have @argc valid C strings,
/// and @config_file and @term must be valid C strings.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn kmscon_conf_load_main(
    ctx: *mut conf_ctx,
    argc: c_int,
    argv: *const *const c_char,
    config_file: *const c_char,
    term: *const c_char,
) -> c_int {
    let Some(ctx) = (unsafe { ctx.as_mut() }) else {
        return -EINVAL;
    };
    let (Some(config_file), Some(term)) = (unsafe { str_arg(config_file) }, unsafe { str_arg(term) }) else {
        return -EINVAL;
    };
    let argv = if argv.is_null() { &[][..] } else { unsafe { slice::from_raw_parts(argv, argc.max(0) as usize) } };
    let args: Vec<String> = argv.iter().map(|&arg| unsafe { str_arg(arg) }.unwrap_or_default().into_owned()).collect();
    ctx.load_main(&args, &config_file, &term);
    0
}

/// # Safety
///
/// @ctx and @main must be valid and distinct configurations, and @seat a
/// valid C string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn kmscon_conf_load_seat(
    ctx: *mut conf_ctx,
    main: *const conf_ctx,
    seat: *const c_char,
) -> c_int {
    if ptr::eq(ctx, main) {
        return -EINVAL;
    }
    let (Some(ctx), Some(main), Some(seat)) =
        (unsafe { ctx.as_mut() }, unsafe { main.as_ref() }, unsafe { str_arg(seat) })
    else {
        return -EINVAL;
    };
    ctx.load_seat(main, &seat);
    0
}

/// # Safety
///
/// @grab must be NULL or come from a configuration, and @ev_syms must point
/// to @ev_num_syms keysyms.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn conf_grab_matches(
    grab: *const Grab,
    ev_mods: c_uint,
    ev_num_syms: c_uint,
    ev_syms: *const u32,
) -> bool {
    let Some(grab) = (unsafe { grab.as_ref() }) else {
        return false;
    };
    let syms =
        if ev_syms.is_null() { &[][..] } else { unsafe { slice::from_raw_parts(ev_syms, ev_num_syms as usize) } };
    grab.matches(ev_mods, syms)
}

/// Gets the video mode set for an output. Returns false if there is none.
///
/// # Safety
///
/// @conf must be a valid configuration, @gpu and @connector valid C strings,
/// and the other pointers valid for writes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn config_get_mode(
    conf: *mut kmscon_conf_t,
    gpu: *const c_char,
    connector: *const c_char,
    width: *mut c_uint,
    height: *mut c_uint,
    rate: *mut c_uint,
) -> bool {
    let Some(config) = (unsafe { conf.as_ref() }).and_then(|c| unsafe { c.outputs.as_ref() }) else {
        return false;
    };
    let (gpu, connector) =
        (unsafe { str_arg(gpu) }.unwrap_or_default(), unsafe { str_arg(connector) }.unwrap_or_default());
    let Some(mode) = config.mode(&gpu, &connector) else {
        return false;
    };
    unsafe {
        *width = mode.width;
        *height = mode.height;
        *rate = mode.refresh_rate;
    }
    true
}

/// Gets the rotation of an output, and whether it's enabled
///
/// # Safety
///
/// @conf must be a valid configuration, @gpu and @connector valid C strings,
/// and the other pointers valid for writes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn config_get_screen(
    conf: *mut kmscon_conf_t,
    gpu: *const c_char,
    connector: *const c_char,
    orientation: *mut c_uint,
    enabled: *mut bool,
) {
    let config = unsafe { conf.as_ref() }.and_then(|c| unsafe { c.outputs.as_ref() });
    let (gpu, connector) =
        (unsafe { str_arg(gpu) }.unwrap_or_default(), unsafe { str_arg(connector) }.unwrap_or_default());
    let (rotation, on) = config.map_or((super::Rotation::Normal, true), |c| c.screen(&gpu, &connector));
    unsafe {
        *orientation = rotation as c_uint;
        *enabled = on;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn cstr(p: *const c_char) -> Option<String> {
        unsafe { str_arg(p) }.map(|s| s.into_owned())
    }

    fn load(dir: &Path, args: &[&str]) -> Box<conf_ctx> {
        let mut ctx = conf_ctx::new();
        let mut args: Vec<String> = args.iter().map(|s| s.to_string()).collect();
        args.insert(0, "kmscon".into());
        ctx.load_main(&args, dir.join("kmscon.toml").to_str().unwrap(), "kmscon");
        ctx
    }

    fn tmpdir(name: &str, toml: Option<&str>) -> std::path::PathBuf {
        let dir = std::env::temp_dir().join(format!("kmscon-config-{}-{name}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();
        if let Some(toml) = toml {
            fs::write(dir.join("kmscon.toml"), toml).unwrap();
        }
        dir
    }

    #[test]
    fn defaults() {
        let dir = tmpdir("defaults", None);
        let ctx = load(&dir, &[]);
        let c = &ctx.conf;
        assert!(!c.exit && c.switchvt && c.issue && c.drm && c.mouse);
        assert_eq!(cstr(c.term).as_deref(), Some("kmscon"));
        assert_eq!(cstr(c.vt), None);
        assert_eq!(cstr(c.issue_path), None);
        assert_eq!(cstr(c.multi_monitor).as_deref(), Some("scaled"));
        let argv: Vec<_> = (0..3).map(|i| cstr(unsafe { *c.argv.add(i) })).collect();
        assert_eq!(argv, [Some("/bin/login".into()), Some("-p".into()), None]);
        assert!(unsafe { conf_grab_matches(c.grab_lock, super::super::grab::LOGO, 1, &0x6c) });
        assert!(!unsafe { conf_grab_matches(c.grab_reboot, 0, 1, &0x6c) });
        assert!(!unsafe { conf_grab_matches(ptr::null(), 0, 1, &0x6c) });
        fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn main_and_seat() {
        let dir = tmpdir(
            "seat",
            Some(
                "[terminal]\nterm = \"xterm\"\n[issue]\npath = [\"/a\", \"/b\"]\n\
                 [[video.output]]\nconnector = \"HDMI-1\"\nmode = \"800x600@75\"\n\
                 [seat.seat1.font]\nsize = 30\n[seat.seat1.issue]\nshow = true\n",
            ),
        );
        let main = load(&dir, &["--no-issue", "--vt", "3", "--login", "--", "/bin/sh"]);
        let c = &main.conf;
        assert_eq!(cstr(c.term).as_deref(), Some("xterm"));
        assert_eq!(cstr(c.issue_path).as_deref(), Some("/a:/b"));
        assert_eq!(cstr(c.vt).as_deref(), Some("/dev/tty3"));
        assert!(!c.issue);
        assert_eq!(c.font_size, 0);

        let (mut w, mut h, mut r) = (0, 0, 0);
        let conf = &main.conf as *const _ as *mut _;
        assert!(unsafe { config_get_mode(conf, c"gpu0".as_ptr(), c"HDMI-1".as_ptr(), &mut w, &mut h, &mut r) });
        assert_eq!((w, h, r), (800, 600, 75));
        assert!(!unsafe { config_get_mode(conf, c"gpu0".as_ptr(), c"DP-1".as_ptr(), &mut w, &mut h, &mut r) });

        let mut seat = conf_ctx::new();
        seat.load_seat(&main, "seat1");
        let c = &seat.conf;
        assert_eq!(c.font_size, 30);
        assert_eq!(cstr(c.term).as_deref(), Some("xterm"));
        // The command line overrides the seat tables
        assert!(!c.issue);
        assert_eq!(cstr(unsafe { *c.argv }).as_deref(), Some("/bin/sh"));

        let mut seat0 = conf_ctx::new();
        seat0.load_seat(&main, "seat0");
        assert_eq!(seat0.conf.font_size, 0);
        fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn config_option() {
        let dir = tmpdir("option", Some("[font]\nsize = 12\n"));
        let other = dir.join("other.toml");
        fs::write(&other, "[font]\nsize = 20\n").unwrap();
        // --config replaces the default file
        let ctx = load(&dir, &["--config", other.to_str().unwrap()]);
        assert_eq!(ctx.conf.font_size, 20);
        assert_eq!(ctx.file.as_ref().map(|f| f.0.as_str()), other.to_str());
        // A missing file gives the defaults
        let ctx = load(&dir, &["-c", dir.join("missing.toml").to_str().unwrap()]);
        assert_eq!(ctx.conf.font_size, 0);
        assert!(ctx.file.is_none());
        fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn invalid_utf8_is_replaced() {
        let dir = tmpdir("utf8", None);
        fs::write(dir.join("kmscon.toml"), b"# caf\xe9 \xff\n[font]\nsize = 20\nname = \"a\xfe\"\n").unwrap();
        let ctx = load(&dir, &[]);
        assert_eq!(ctx.config.font_size, 20);
        assert_eq!(ctx.config.font_name, "a\u{fffd}");
        fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn invalid_file_is_ignored() {
        let dir = tmpdir("invalid", Some("[font]\nsize = = 3\n"));
        let ctx = load(&dir, &[]);
        assert_eq!(ctx.config, Config { term: "kmscon".into(), ..Config::default() });
        assert!(ctx.file.is_none());
        fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn help_and_version() {
        let dir = tmpdir("help", None);
        assert!(load(&dir, &["--help"]).conf.exit);
        let ctx = load(&dir, &["-V", "-v"]);
        assert!(ctx.conf.exit && ctx.conf.version && ctx.conf.verbose);
        fs::remove_dir_all(dir).unwrap();
    }
}
