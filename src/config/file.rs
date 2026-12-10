// SPDX-License-Identifier: MIT
//
// kmscon - kmscon.toml
//
// Applies the settings of kmscon.toml to a Config. An unknown option or an
// invalid value is logged, with its line number, and ignored, so that a typo
// doesn't prevent kmscon from starting.

use std::cell::RefCell;

use toml_span::value::{Table, Value, ValueInner};

use super::grab::{Grab, parse_shortcut};
use super::{Config, Gpus, LOG_LEVELS, Mode, Output, PALETTE_COLORS, Rotation};
use crate::shl::log::log_warn;
use crate::tsm::Palette;

const LOG_SUBSYSTEM: &str = "config";

/// The highest VT number, MAX_NR_CONSOLES in the kernel
const MAX_VT: u32 = 63;

/// The VT number of the key of a [vt.<N>] table, if it's valid. The number is
/// written without leading zero or sign, so a VT has a single key.
fn vt_number(key: &str) -> Option<u32> {
    let vt = key.parse().ok().filter(|n| (1..=MAX_VT).contains(n))?;
    (vt.to_string() == key).then_some(vt)
}

/// A parsed kmscon.toml
pub struct Document<'a> {
    name: &'a str,
    src: &'a str,
    root: Value<'a>,
}

/// Returns the line of byte @offset in @src, starting at 1
fn line(src: &str, offset: usize) -> usize {
    src.as_bytes()[..offset.min(src.len())].iter().filter(|&&c| c == b'\n').count() + 1
}

impl<'a> Document<'a> {
    /// Parses @src. @name is the file name, for the messages.
    pub fn parse(name: &'a str, src: &'a str) -> Result<Document<'a>, String> {
        match toml_span::parse(src) {
            Ok(root) => Ok(Document { name, src, root }),
            Err(err) => Err(format!("{}:{}: {}", name, line(src, err.span.start), err)),
        }
    }

    fn root(&self) -> &Table<'a> {
        // toml_span::parse() always returns a table
        self.root.as_table().expect("the TOML root is a table")
    }

    /// The names of the [seat.<name>] tables
    pub fn seats(&self) -> Vec<String> {
        self.root()
            .get("seat")
            .and_then(Value::as_table)
            .map(|seats| seats.keys().map(|k| k.name.to_string()).collect())
            .unwrap_or_default()
    }

    /// Applies the main tables to @config. Logs the errors if @verbose.
    pub fn apply(&self, config: &mut Config, verbose: bool) {
        let reader = Reader::new(self, verbose);
        reader.apply(config, self.root(), true);
        reader.flush();
    }

    /// The numbers of the valid [vt.<N>] tables
    pub fn vts(&self) -> Vec<u32> {
        self.root()
            .get("vt")
            .and_then(Value::as_table)
            .map(|vts| {
                let mut vts: Vec<_> = vts.keys().filter_map(|k| vt_number(&k.name)).collect();
                vts.sort();
                vts
            })
            .unwrap_or_default()
    }

    /// Applies the tables of a seat to @config: [vt.<vt>] when it runs on
    /// the VT number @vt, or [seat.<seat>] if @vt is 0, on a seat without
    /// VT. Logs the errors if @verbose.
    pub fn apply_seat(&self, config: &mut Config, seat: &str, vt: u32, verbose: bool) {
        let reader = Reader::new(self, verbose);
        let (table, name) = if vt > 0 {
            let vts = self.root().get("vt").and_then(Value::as_table);
            (vts.and_then(|vts| vts.get(vt.to_string().as_str())), format!("vt.{vt}"))
        } else {
            let seats = self.root().get("seat").and_then(Value::as_table);
            (seats.and_then(|s| s.get(seat)), format!("seat.{seat}"))
        };
        if let Some(table) = table.and_then(|table| reader.table(table, &name)) {
            reader.apply(config, table, false);
        }
        reader.flush();
    }
}

fn set<T>(dst: &mut T, value: Option<T>) {
    if let Some(value) = value {
        *dst = value;
    }
}

/// Parses a video mode, "<width>x<height>" or "<width>x<height>@<rate>"
fn parse_mode(s: &str) -> Option<Mode> {
    let (size, rate) = match s.split_once('@') {
        Some((size, rate)) => (size, rate.parse().ok()?),
        None => (s, 0),
    };
    let (width, height) = size.split_once('x')?;
    let mode = Mode { width: width.parse().ok()?, height: height.parse().ok()?, refresh_rate: rate };
    (mode.width > 0 && mode.height > 0).then_some(mode)
}

/// Parses a color, "#rrggbb"
fn parse_color(s: &str) -> Option<[u8; 3]> {
    let hex = s.strip_prefix('#').filter(|h| h.len() == 6 && h.bytes().all(|c| c.is_ascii_hexdigit()))?;
    let byte = |i: usize| u8::from_str_radix(&hex[i..i + 2], 16).ok();
    Some([byte(0)?, byte(2)?, byte(4)?])
}

struct Reader<'a, 'b> {
    doc: &'b Document<'a>,
    verbose: bool,
    /// The errors, with their offset in the file
    errors: RefCell<Vec<(usize, String)>>,
}

impl<'a, 'b> Reader<'a, 'b> {
    fn warn(&self, value: &Value, msg: &str) {
        self.warn_at(value.span.start, msg);
    }

    fn new(doc: &'b Document<'a>, verbose: bool) -> Self {
        Reader { doc, verbose, errors: RefCell::new(Vec::new()) }
    }

    fn warn_at(&self, offset: usize, msg: &str) {
        self.errors.borrow_mut().push((offset, msg.to_owned()));
    }

    /// Logs the errors, in the order of the file, as the tables are sorted
    /// by name
    fn flush(&self) {
        let mut errors = self.errors.take();
        errors.sort_by_key(|&(offset, _)| offset);
        if self.verbose {
            for (offset, msg) in errors {
                log_warn!("{}:{}: {}, ignored", self.doc.name, line(self.doc.src, offset), msg);
            }
        }
    }

    fn type_error(&self, value: &Value, expected: &str) {
        self.warn(value, &format!("expected {expected}, found {}", value.as_ref().type_str()));
    }

    fn table<'v, 't>(&self, value: &'v Value<'t>, name: &str) -> Option<&'v Table<'t>> {
        let table = value.as_table();
        if table.is_none() {
            self.type_error(value, &format!("a table for [{name}]"));
        }
        table
    }

    /// Calls @f for each option of the table [@name]. @f returns false for
    /// an unknown option.
    fn each(&self, name: &str, value: &Value, mut f: impl FnMut(&str, &Value) -> bool) {
        let Some(table) = self.table(value, name) else {
            return;
        };
        for (key, value) in table {
            if !f(&key.name, value) {
                self.warn_at(key.span.start, &format!("unknown option '{}' in [{name}]", key.name));
            }
        }
    }

    fn bool(&self, value: &Value) -> Option<bool> {
        let b = value.as_bool();
        if b.is_none() {
            self.type_error(value, "true or false");
        }
        b
    }

    fn uint(&self, value: &Value) -> Option<u32> {
        let Some(n) = value.as_integer() else {
            self.type_error(value, "a number");
            return None;
        };
        let n = u32::try_from(n).ok();
        if n.is_none() {
            self.warn(value, "the number is out of range");
        }
        n
    }

    fn string(&self, value: &Value) -> Option<String> {
        let Some(s) = value.as_str() else {
            self.type_error(value, "a string");
            return None;
        };
        if s.contains('\0') {
            self.warn(value, "the string contains a NUL character");
            return None;
        }
        Some(s.to_owned())
    }

    /// A string, None for an empty string
    fn optional_string(&self, value: &Value) -> Option<Option<String>> {
        self.string(value).map(|s| (!s.is_empty()).then_some(s))
    }

    fn string_list(&self, value: &Value) -> Option<Vec<String>> {
        let Some(array) = value.as_array() else {
            self.type_error(value, "a list of strings");
            return None;
        };
        array.iter().map(|v| self.string(v)).collect()
    }

    fn choice<T: Copy>(&self, value: &Value, choices: &[(&str, T)]) -> Option<T> {
        let s = self.string(value)?;
        let choice = choices.iter().find(|(name, _)| *name == s).map(|&(_, v)| v);
        if choice.is_none() {
            let names: Vec<_> = choices.iter().map(|(name, _)| format!("\"{name}\"")).collect();
            self.warn(value, &format!("invalid value \"{s}\", expected {}", names.join(", ")));
        }
        choice
    }

    /// One shortcut, or a list of shortcuts
    fn grab(&self, value: &Value) -> Option<Grab> {
        let strings = match value.as_ref() {
            ValueInner::String(_) => vec![self.string(value)?],
            ValueInner::Array(_) => self.string_list(value)?,
            _ => {
                self.type_error(value, "a shortcut or a list of shortcuts");
                return None;
            }
        };
        let mut shortcuts = Vec::new();
        for s in strings.iter().filter(|s| !s.is_empty()) {
            match parse_shortcut(s) {
                Ok(shortcut) => shortcuts.push(shortcut),
                Err(err) => {
                    self.warn(value, &err);
                    return None;
                }
            }
        }
        Some(Grab(shortcuts))
    }

    fn apply(&self, c: &mut Config, root: &Table, main: bool) {
        for (key, value) in root {
            let name = key.name.as_ref();
            match name {
                "log-level" => set(&mut c.log_level, self.choice(value, &LOG_LEVELS)),
                "libseat" => set(&mut c.libseat, self.bool(value)),
                "session" => self.each(name, value, |k, v| {
                    match k {
                        "max" => set(&mut c.session_max, self.uint(v)),
                        "keyboard-control" => set(&mut c.session_keyboard_control, self.bool(v)),
                        _ => return false,
                    }
                    true
                }),
                "terminal" => self.each(name, value, |k, v| {
                    match k {
                        "term" => set(&mut c.term, self.string(v).filter(|s| !s.is_empty())),
                        "login" => match self.string_list(v) {
                            Some(login) if login.is_empty() => self.warn(v, "the login command is empty"),
                            login => set(&mut c.login, login),
                        },
                        "reset-env" => set(&mut c.reset_env, self.bool(v)),
                        "scrollback" => set(&mut c.scrollback, self.uint(v)),
                        "backspace-sends-delete" => set(&mut c.backspace_sends_delete, self.bool(v)),
                        "bell" => set(&mut c.bell, self.bool(v)),
                        "blink" => set(&mut c.blink, self.bool(v)),
                        "lock-timeout" => set(&mut c.lock_timeout, self.uint(v)),
                        _ => return false,
                    }
                    true
                }),
                "issue" => self.each(name, value, |k, v| {
                    match k {
                        "show" => set(&mut c.issue, self.bool(v)),
                        "path" => match self.string_list(v) {
                            Some(path) if path.iter().any(|p| p.contains(':')) => self.warn(v, "a path contains ':'"),
                            path => set(&mut c.issue_path, path.map(Some)),
                        },
                        _ => return false,
                    }
                    true
                }),
                "asciicast" => self.each(name, value, |k, v| {
                    match k {
                        "file" => set(&mut c.asciicast, self.optional_string(v)),
                        "loop" => set(&mut c.asciicast_loop, self.bool(v)),
                        _ => return false,
                    }
                    true
                }),
                "keyboard" => self.each(name, value, |k, v| {
                    match k {
                        "model" => set(&mut c.xkb_model, self.optional_string(v)),
                        "layout" => set(&mut c.xkb_layout, self.optional_string(v)),
                        "variant" => set(&mut c.xkb_variant, self.optional_string(v)),
                        "options" => set(&mut c.xkb_options, self.optional_string(v)),
                        "keymap" => set(&mut c.xkb_keymap, self.optional_string(v)),
                        "compose-file" => set(&mut c.xkb_compose_file, self.optional_string(v)),
                        "repeat-delay" => set(&mut c.repeat_delay, self.uint(v)),
                        "repeat-interval" => set(&mut c.repeat_interval, self.uint(v)),
                        _ => return false,
                    }
                    true
                }),
                "mouse" => self.each(name, value, |k, v| {
                    match k {
                        "enabled" => set(&mut c.mouse, self.bool(v)),
                        "natural-scrolling" => set(&mut c.natural_scrolling, self.bool(v)),
                        "swap-buttons" => set(&mut c.swap_buttons, self.bool(v)),
                        _ => return false,
                    }
                    true
                }),
                "keys" => self.each(name, value, |k, v| {
                    let keys = &mut c.keys;
                    let grab = match k {
                        "fbcon-vt-switch" => {
                            set(&mut c.fbcon_vt_switch, self.bool(v));
                            return true;
                        }
                        "scroll-up" => &mut keys.scroll_up,
                        "scroll-down" => &mut keys.scroll_down,
                        "page-up" => &mut keys.page_up,
                        "page-down" => &mut keys.page_down,
                        "zoom-in" => &mut keys.zoom_in,
                        "zoom-out" => &mut keys.zoom_out,
                        "session-next" => &mut keys.session_next,
                        "session-prev" => &mut keys.session_prev,
                        "session-close" => &mut keys.session_close,
                        "terminal-new" => &mut keys.terminal_new,
                        "rotate-cw" => &mut keys.rotate_cw,
                        "rotate-ccw" => &mut keys.rotate_ccw,
                        "reboot" => &mut keys.reboot,
                        "lock" => &mut keys.lock,
                        _ => return false,
                    };
                    set(grab, self.grab(v));
                    true
                }),
                "video" => self.each(name, value, |k, v| {
                    match k {
                        "drm" => set(&mut c.drm, self.bool(v)),
                        "hwaccel" => set(&mut c.hwaccel, self.bool(v)),
                        "gpus" => set(
                            &mut c.gpus,
                            self.choice(v, &[("all", Gpus::All), ("aux", Gpus::Aux), ("primary", Gpus::Primary)]),
                        ),
                        "keep-mode" => set(&mut c.keep_mode, self.bool(v)),
                        "multi-monitor" => set(
                            &mut c.multi_monitor,
                            self.choice(v, &[("scaled", "scaled"), ("largest", "largest"), ("clone", "clone")])
                                .map(String::from),
                        ),
                        "dpms-timeout" => set(&mut c.dpms_timeout, self.uint(v)),
                        "software-cursor" => set(&mut c.software_cursor, self.bool(v)),
                        "output" => set(&mut c.outputs, self.outputs(v)),
                        _ => return false,
                    }
                    true
                }),
                "font" => self.each(name, value, |k, v| {
                    match k {
                        "engine" => set(&mut c.font_engine, self.optional_string(v)),
                        "name" => set(&mut c.font_name, self.string(v).filter(|s| !s.is_empty())),
                        "size" => set(&mut c.font_size, self.uint(v)),
                        _ => return false,
                    }
                    true
                }),
                "palette" => self.each(name, value, |k, v| {
                    if k == "name" {
                        set(&mut c.palette, self.palette_name(v));
                    } else if let Some(i) = PALETTE_COLORS.iter().position(|&color| color == k) {
                        set(&mut c.custom_palette[i], self.color(v));
                    } else {
                        return false;
                    }
                    true
                }),
                "seat" if main => {
                    // Checked by Document::apply_seat()
                    let _ = self.table(value, "seat");
                }
                "vt" if main => {
                    // Checked by Document::apply_seat(), except the numbers
                    for (key, _) in self.table(value, "vt").into_iter().flatten() {
                        if vt_number(&key.name).is_none() {
                            let msg = format!("invalid VT number '{}' in [vt], expected 1 to {MAX_VT}", key.name);
                            self.warn_at(key.span.start, &msg);
                        }
                    }
                }
                _ if value.as_table().is_some() => self.warn_at(key.span.start, &format!("unknown table [{name}]")),
                _ => self.warn_at(key.span.start, &format!("unknown option '{name}'")),
            }
        }
    }

    fn palette_name(&self, value: &Value) -> Option<Option<String>> {
        let mut choices = vec![("default", None), ("custom", Some("custom"))];
        choices.extend(Palette::NAMES.iter().map(|&name| (name, Some(name))));
        self.choice(value, &choices).map(|name| name.map(String::from))
    }

    fn color(&self, value: &Value) -> Option<[u8; 3]> {
        let s = self.string(value)?;
        let color = parse_color(&s);
        if color.is_none() {
            self.warn(value, &format!("invalid color \"{s}\", expected \"#rrggbb\""));
        }
        color
    }

    /// The [[video.output]] tables
    fn outputs(&self, value: &Value) -> Option<Vec<Output>> {
        let Some(array) = value.as_array() else {
            self.type_error(value, "[[video.output]] tables");
            return None;
        };
        let mut outputs = Vec::new();
        for value in array {
            let mut output = Output::default();
            self.each("video.output", value, |k, v| {
                match k {
                    "gpu" => set(&mut output.gpu, self.optional_string(v)),
                    "connector" => set(&mut output.connector, self.optional_string(v)),
                    "mode" => {
                        if let Some(s) = self.string(v) {
                            match parse_mode(&s) {
                                Some(mode) => output.mode = Some(mode),
                                None => self
                                    .warn(v, &format!("invalid mode \"{s}\", expected \"<width>x<height>[@<rate>]\"")),
                            }
                        }
                    }
                    "rotation" => set(
                        &mut output.rotation,
                        self.choice(
                            v,
                            &[
                                ("normal", Rotation::Normal),
                                ("left", Rotation::Left),
                                ("right", Rotation::Right),
                                ("upside-down", Rotation::UpsideDown),
                            ],
                        )
                        .map(Some),
                    ),
                    "enabled" => set(&mut output.enabled, self.bool(v).map(Some)),
                    _ => return false,
                }
                true
            });
            if value.as_table().is_some() {
                outputs.push(output);
            }
        }
        Some(outputs)
    }
}

#[cfg(test)]
mod tests {
    use super::super::grab::{CONTROL, SHIFT};
    use super::*;
    use crate::shl::log::Severity;

    fn load(src: &str) -> Config {
        let mut config = Config::default();
        Document::parse("test.toml", src).unwrap().apply(&mut config, false);
        config
    }

    #[test]
    fn empty() {
        assert_eq!(load(""), Config::default());
        assert_eq!(load("# only a comment\n\n"), Config::default());
    }

    #[test]
    fn all_options() {
        let c = load(
            r##"
log-level = "debug"
libseat = true

[session]
max = 6
keyboard-control = true

[terminal]
term = "xterm"
login = ["/bin/bash", "-l"]
reset-env = false
scrollback = 5000
backspace-sends-delete = false
bell = true
blink = false
lock-timeout = 300

[issue]
show = false
path = ["/etc/issue", "/etc/issue.d"]

[asciicast]
file = "/tmp/a.cast"
loop = true

[keyboard]
model = "pc105"
layout = "fr"
variant = "azerty"
options = "compose:ralt"
keymap = "/etc/keymap.xkb"
compose-file = "/etc/Compose"
repeat-delay = 300
repeat-interval = 30

[mouse]
enabled = false
natural-scrolling = true
swap-buttons = true

[keys]
scroll-up = "Ctrl+Shift+Up"
zoom-in = ["Ctrl+plus", "Ctrl+KP_Add"]
lock = ""
reboot = []
fbcon-vt-switch = false

[video]
drm = false
hwaccel = true
gpus = "primary"
keep-mode = true
multi-monitor = "largest"
dpms-timeout = 0
software-cursor = true

[[video.output]]
gpu = "pci-0000:0d:00.0"
connector = "HDMI-A-1"
mode = "1920x1080@60"

[[video.output]]
connector = "VGA-1"
rotation = "upside-down"
enabled = false

[font]
engine = "freetype"
name = "DejaVu Sans Mono"
size = 16

[palette]
name = "custom"
red = "#FF0102"
background = "#101010"
"##,
        );
        assert_eq!(c.log_level, Severity::Debug);
        assert!(c.libseat);
        assert_eq!((c.session_max, c.session_keyboard_control), (6, true));
        assert_eq!(c.term, "xterm");
        assert_eq!(c.login, ["/bin/bash", "-l"]);
        assert!(!c.reset_env && !c.backspace_sends_delete && c.bell && !c.blink);
        assert_eq!((c.scrollback, c.lock_timeout), (5000, 300));
        assert!(!c.issue);
        assert_eq!(c.issue_path.as_deref(), Some(&["/etc/issue".to_string(), "/etc/issue.d".to_string()][..]));
        assert_eq!(c.asciicast.as_deref(), Some("/tmp/a.cast"));
        assert!(c.asciicast_loop);
        assert_eq!(c.xkb_model.as_deref(), Some("pc105"));
        assert_eq!(c.xkb_layout.as_deref(), Some("fr"));
        assert_eq!(c.xkb_variant.as_deref(), Some("azerty"));
        assert_eq!(c.xkb_options.as_deref(), Some("compose:ralt"));
        assert_eq!(c.xkb_keymap.as_deref(), Some("/etc/keymap.xkb"));
        assert_eq!(c.xkb_compose_file.as_deref(), Some("/etc/Compose"));
        assert_eq!((c.repeat_delay, c.repeat_interval), (300, 30));
        assert!(!c.mouse && c.natural_scrolling && c.swap_buttons);
        assert_eq!(c.keys.scroll_up, Grab::new(&[(CONTROL | SHIFT, 0xff52)]));
        assert_eq!(c.keys.zoom_in, Grab::new(&[(CONTROL, 0x2b), (CONTROL, 0xffab)]));
        assert_eq!(c.keys.lock, Grab::default());
        assert_eq!(c.keys.reboot, Grab::default());
        assert_eq!(c.keys.page_up, Config::default().keys.page_up);
        assert!(!c.fbcon_vt_switch);
        assert!(!c.drm && c.hwaccel && c.keep_mode && c.software_cursor);
        assert_eq!(c.gpus, Gpus::Primary);
        assert_eq!(c.multi_monitor, "largest");
        assert_eq!(c.dpms_timeout, 0);
        assert_eq!(
            c.outputs,
            [
                Output {
                    gpu: Some("pci-0000:0d:00.0".into()),
                    connector: Some("HDMI-A-1".into()),
                    mode: Some(Mode { width: 1920, height: 1080, refresh_rate: 60 }),
                    ..Output::default()
                },
                Output {
                    connector: Some("VGA-1".into()),
                    rotation: Some(Rotation::UpsideDown),
                    enabled: Some(false),
                    ..Output::default()
                },
            ]
        );
        assert_eq!(c.font_engine.as_deref(), Some("freetype"));
        assert_eq!(c.font_name, "DejaVu Sans Mono");
        assert_eq!(c.font_size, 16);
        assert_eq!(c.palette.as_deref(), Some("custom"));
        assert_eq!(c.custom_palette[1], [0xff, 0x01, 0x02]);
        assert_eq!(c.custom_palette[17], [0x10, 0x10, 0x10]);
        assert_eq!(c.custom_palette[0], [0, 0, 0]);
    }

    #[test]
    fn invalid_values_are_ignored() {
        let c = load(
            r##"
log-level = "loud"
unknown = 1
[unknown-table]
a = 1
[terminal]
scrollback = -1
blink = "yes"
login = []
term = ""
unknown = true
[issue]
path = ["/etc/issue:/run/issue"]
[keys]
lock = "Hyper+l"
zoom-in = ["Ctrl+plus", "Ctrl+nokey"]
[video]
gpus = "some"
output = 3
[palette]
name = "nope"
red = "#12345"
blue = [0, 0, 255]
[font]
size = 99999999999
"##,
        );
        assert_eq!(c, Config::default());
    }

    #[test]
    fn modes_and_colors() {
        assert_eq!(parse_mode("640x480"), Some(Mode { width: 640, height: 480, refresh_rate: 0 }));
        assert_eq!(parse_mode("640x480@75"), Some(Mode { width: 640, height: 480, refresh_rate: 75 }));
        for invalid in ["", "640", "640x", "x480", "0x480", "640x0", "640x480@", "640x480@x", "-1x480"] {
            assert_eq!(parse_mode(invalid), None, "{invalid}");
        }
        assert_eq!(parse_color("#00ff7F"), Some([0, 0xff, 0x7f]));
        for invalid in ["", "#", "00ff7f", "#00ff7", "#00ff7f0", "#00gg7f", "#+0ff7f"] {
            assert_eq!(parse_color(invalid), None, "{invalid}");
        }
    }

    #[test]
    fn palettes() {
        assert_eq!(load("[palette]\nname = \"solarized\"").palette.as_deref(), Some("solarized"));
        assert_eq!(load("[palette]\nname = \"default\"").palette, None);
    }

    #[test]
    fn seats() {
        let src = r#"
[font]
size = 12
name = "main"
[keyboard]
layout = "us"

[seat.seat1.font]
size = 24
[seat.seat1.keyboard]
variant = "intl"

[seat.seat2]
libseat = true
"#;
        let doc = Document::parse("test.toml", src).unwrap();
        assert_eq!(doc.seats(), ["seat1", "seat2"]);

        let mut c = Config::default();
        doc.apply(&mut c, false);
        assert_eq!((c.font_size, c.xkb_variant.as_deref()), (12, None));

        doc.apply_seat(&mut c, "seat1", 0, false);
        assert_eq!(c.font_size, 24);
        assert_eq!(c.font_name, "main");
        assert_eq!(c.xkb_layout.as_deref(), Some("us"));
        assert_eq!(c.xkb_variant.as_deref(), Some("intl"));
        assert!(!c.libseat);

        let mut c = Config::default();
        doc.apply_seat(&mut c, "seat0", 0, false);
        assert_eq!(c, Config::default());
    }

    #[test]
    fn vts() {
        let src = r#"
[font]
size = 12
[vt.2.font]
size = 24
[vt.3.keyboard]
layout = "fr"
[vt.10]
[vt.0]
[vt.64]
[vt.tty4]
[vt.02.font]
size = 36
[vt."+5"]
[seat.seat0.font]
size = 30
"#;
        let doc = Document::parse("test.toml", src).unwrap();
        assert_eq!(doc.vts(), [2, 3, 10]);

        let seat = |seat: &str, vt: u32| {
            let mut c = Config::default();
            doc.apply(&mut c, false);
            doc.apply_seat(&mut c, seat, vt, false);
            c
        };
        // [vt.02] is not VT 2
        assert_eq!(seat("seat0", 2).font_size, 24);
        assert_eq!(seat("seat0", 3).xkb_layout.as_deref(), Some("fr"));
        // On a VT, only the [vt.<N>] table applies
        assert_eq!(seat("seat0", 4).font_size, 12);
        // Without VT, [seat.<name>]
        assert_eq!(seat("seat0", 0).font_size, 30);

        let reader = Reader::new(&doc, false);
        reader.apply(&mut Config::default(), doc.root(), true);
        let mut errors = reader.errors.take();
        errors.sort();
        let errors: Vec<_> = errors.into_iter().map(|(_, msg)| msg).collect();
        assert_eq!(
            errors,
            [
                "invalid VT number '0' in [vt], expected 1 to 63",
                "invalid VT number '64' in [vt], expected 1 to 63",
                "invalid VT number 'tty4' in [vt], expected 1 to 63",
                "invalid VT number '02' in [vt], expected 1 to 63",
                "invalid VT number '+5' in [vt], expected 1 to 63",
            ]
        );
    }

    #[test]
    fn syntax_errors() {
        let err = Document::parse("kmscon.toml", "[font]\nsize = \n").err().unwrap();
        assert!(err.starts_with("kmscon.toml:2: "), "{err}");
        assert!(Document::parse("kmscon.toml", "[font]\n[font]\n").is_err());
    }

    /// Feeds mutated configurations to the parser: it must never panic, as
    /// kmscon must run whatever the file contains.
    #[test]
    fn never_panics() {
        // The example, with all the settings uncommented, also in a seat
        let example: String = include_str!("../../scripts/etc/kmscon.toml.example")
            .lines()
            .map(|l| match l.strip_prefix('#') {
                Some(rest) if !rest.starts_with([' ', '\t']) && !rest.is_empty() => rest,
                _ => l,
            })
            .flat_map(|l| [l, "\n"])
            .collect();
        let seat = example.replace("\n[", "\n[seat.seat1.").replace("[seat.seat1.[", "[[seat.seat1.");
        let vt = example.replace("\n[", "\n[vt.2.").replace("[vt.2.[", "[[vt.2.");
        let bases = [example.clone(), format!("{example}{seat}"), format!("{example}{vt}"), String::new()];
        let tokens = [
            "[",
            "]",
            "[[",
            "]]",
            "{",
            "}",
            "\"",
            "'",
            "\"\"\"",
            "=",
            ",",
            ".",
            "\n",
            "#",
            "\\",
            "\\u0000",
            "seat.",
            "seat",
            "vt.",
            "vt.2.",
            "-",
            "+",
            "0x",
            "1e999",
            "99999999999999999999",
            "-1",
            "nan",
            "inf",
            "true",
            "[]",
            "{}",
            "é",
            "\u{0}",
            "\u{feff}",
            "\u{fffd}",
            "Ctrl+",
            "Ctrl++",
            "+",
            "x@",
            "@",
            "1920x1080@",
            "#zz",
            "video.output",
            "font",
            "keys",
            "palette",
            "size",
            "name",
            "mode",
            "1979-05-27T07:32:00Z",
        ];

        // xorshift, deterministic
        let mut state = 0x2545_f491_4f6c_dd1du64;
        let mut rand = |n: usize| {
            state ^= state << 13;
            state ^= state >> 7;
            state ^= state << 17;
            (state % n.max(1) as u64) as usize
        };
        let boundary = |s: &str, mut i: usize| {
            while !s.is_char_boundary(i) {
                i -= 1;
            }
            i
        };

        for _ in 0..20000 {
            let mut src = bases[rand(bases.len())].clone();
            for _ in 0..1 + rand(8) {
                let at = boundary(&src, rand(src.len() + 1));
                match rand(4) {
                    0 => src.insert_str(at, tokens[rand(tokens.len())]),
                    1 => {
                        let end = boundary(&src, (at + rand(40)).min(src.len()));
                        src.replace_range(at..end, "");
                    }
                    2 => {
                        let end = boundary(&src, (at + rand(80)).min(src.len()));
                        let copy = src[at..end].to_owned();
                        let to = boundary(&src, rand(src.len() + 1));
                        src.insert_str(to, &copy);
                    }
                    _ => {
                        let c = char::from_u32(rand(0x11_0000) as u32).unwrap_or('?');
                        src.insert(at, c);
                    }
                }
            }
            if let Ok(doc) = Document::parse("fuzz.toml", &src) {
                let mut config = Config::default();
                doc.apply(&mut config, false);
                for seat in doc.seats() {
                    doc.apply_seat(&mut config.clone(), &seat, 0, false);
                }
                for vt in doc.vts() {
                    doc.apply_seat(&mut config.clone(), "seat0", vt, false);
                }
                let _ = (config.mode("gpu", "HDMI-A-1"), config.screen("gpu", "DP-1"));
            }
        }
    }

    #[test]
    fn lines() {
        assert_eq!(line("a\nb\nc", 0), 1);
        assert_eq!(line("a\nb\nc", 2), 2);
        assert_eq!(line("a\nb\nc", 4), 3);
        assert_eq!(line("a\nb\nc", 100), 3);
    }
}
