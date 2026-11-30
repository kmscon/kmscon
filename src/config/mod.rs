// SPDX-License-Identifier: MIT
//
// kmscon - Configuration
//
// The configuration comes from, in order of precedence:
//  - the command line (cli.rs), which only has a few options, mostly used by
//    the systemd units,
//  - the [seat.<name>] tables of kmscon.toml, for a seat,
//  - the main tables of kmscon.toml (file.rs),
//  - the defaults (Config::default()).
//
// The C code reads it as struct kmscon_conf (ffi.rs).

mod cli;
mod ffi;
mod file;
mod grab;

use crate::shl::log::Severity;
pub use grab::Grab;

/// The log level, from log-level, or --silent, --verbose and --debug
pub const LOG_LEVELS: [(&str, Severity); 4] = [
    ("warning", Severity::Warning),
    ("notice", Severity::Notice),
    ("info", Severity::Info),
    ("debug", Severity::Debug),
];

/// enum kmscon_conf_gpu_selection
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub enum Gpus {
    All = 0,
    Aux = 1,
    Primary = 2,
}

/// enum Orientation of render.h
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub enum Rotation {
    Normal = 0,
    Right = 1,
    UpsideDown = 2,
    Left = 3,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Mode {
    pub width: u32,
    pub height: u32,
    /// 0 for any refresh rate
    pub refresh_rate: u32,
}

/// A [[video.output]] table. It applies to the outputs matching gpu and
/// connector, when they are set.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Output {
    pub gpu: Option<String>,
    pub connector: Option<String>,
    pub mode: Option<Mode>,
    pub rotation: Option<Rotation>,
    pub enabled: Option<bool>,
}

impl Output {
    /// How precisely the output matches @gpu and @connector, or None if it
    /// doesn't match. A connector is more precise than a gpu.
    fn precision(&self, gpu: &str, connector: &str) -> Option<u8> {
        let gpu_match = self.gpu.as_deref().map(|g| g == gpu);
        let connector_match = self.connector.as_deref().map(|c| c == connector);
        match (gpu_match, connector_match) {
            (Some(false), _) | (_, Some(false)) => None,
            (Some(true), Some(true)) => Some(3),
            (None, Some(true)) => Some(2),
            (Some(true), None) => Some(1),
            (None, None) => Some(0),
        }
    }
}

/// Returns the most precise output matching @gpu and @connector, among the
/// ones accepted by @filter. The first one wins on equal precision.
pub fn find_output<'a>(
    outputs: &'a [Output],
    gpu: &str,
    connector: &str,
    filter: impl Fn(&Output) -> bool,
) -> Option<&'a Output> {
    let mut best: Option<(u8, &Output)> = None;
    for output in outputs.iter().filter(|o| filter(o)) {
        if let Some(p) = output.precision(gpu, connector)
            && best.is_none_or(|(b, _)| p > b)
        {
            best = Some((p, output));
        }
    }
    best.map(|(_, o)| o)
}

/// The keyboard shortcuts of [keys]
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Keys {
    pub scroll_up: Grab,
    pub scroll_down: Grab,
    pub page_up: Grab,
    pub page_down: Grab,
    pub zoom_in: Grab,
    pub zoom_out: Grab,
    pub session_next: Grab,
    pub session_prev: Grab,
    pub session_close: Grab,
    pub terminal_new: Grab,
    pub rotate_cw: Grab,
    pub rotate_ccw: Grab,
    pub reboot: Grab,
    pub lock: Grab,
}

impl Default for Keys {
    fn default() -> Keys {
        use grab::{CONTROL, LOGO, SHIFT};
        // XKB keysyms
        const UP: u32 = 0xff52;
        const DOWN: u32 = 0xff54;
        const PRIOR: u32 = 0xff55;
        const NEXT: u32 = 0xff56;
        const LEFT: u32 = 0xff51;
        const RIGHT: u32 = 0xff53;
        const BACKSPACE: u32 = 0xff08;
        const RETURN: u32 = 0xff0d;
        const PLUS: u32 = 0x2b;
        const EQUAL: u32 = 0x3d;
        const MINUS: u32 = 0x2d;
        const L: u32 = 0x6c;

        Keys {
            scroll_up: Grab::new(&[(SHIFT, UP)]),
            scroll_down: Grab::new(&[(SHIFT, DOWN)]),
            page_up: Grab::new(&[(SHIFT, PRIOR)]),
            page_down: Grab::new(&[(SHIFT, NEXT)]),
            zoom_in: Grab::new(&[(CONTROL, PLUS), (CONTROL, EQUAL)]),
            zoom_out: Grab::new(&[(CONTROL, MINUS)]),
            session_next: Grab::new(&[(CONTROL | LOGO, RIGHT)]),
            session_prev: Grab::new(&[(CONTROL | LOGO, LEFT)]),
            session_close: Grab::new(&[(CONTROL | LOGO, BACKSPACE)]),
            terminal_new: Grab::new(&[(CONTROL | LOGO, RETURN)]),
            rotate_cw: Grab::new(&[(LOGO, PLUS), (LOGO, EQUAL)]),
            rotate_ccw: Grab::new(&[(LOGO, MINUS)]),
            reboot: Grab::default(),
            lock: Grab::new(&[(LOGO, L)]),
        }
    }
}

/// TSM_COLOR_NUM
pub const TSM_COLOR_NUM: usize = 18;

/// The colors of [palette], in the order of enum tsm_color_index
pub const PALETTE_COLORS: [&str; TSM_COLOR_NUM] = [
    "black",
    "red",
    "green",
    "yellow",
    "blue",
    "magenta",
    "cyan",
    "light-grey",
    "dark-grey",
    "light-red",
    "light-green",
    "light-yellow",
    "light-blue",
    "light-magenta",
    "light-cyan",
    "white",
    "foreground",
    "background",
];

const DEFAULT_PALETTE: [[u8; 3]; TSM_COLOR_NUM] = [
    [0, 0, 0],       // black
    [205, 0, 0],     // red
    [0, 205, 0],     // green
    [205, 205, 0],   // yellow
    [0, 0, 238],     // blue
    [205, 0, 205],   // magenta
    [0, 205, 205],   // cyan
    [229, 229, 229], // light grey
    [127, 127, 127], // dark grey
    [255, 0, 0],     // light red
    [0, 255, 0],     // light green
    [255, 255, 0],   // light yellow
    [92, 92, 255],   // light blue
    [255, 0, 255],   // light magenta
    [0, 255, 255],   // light cyan
    [255, 255, 255], // white
    [229, 229, 229], // foreground
    [0, 0, 0],       // background
];

/// The whole configuration. The field names follow kmscon.toml.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Config {
    // Command line only
    pub vt: Option<String>,
    pub switchvt: bool,
    pub oneshot: bool,

    pub log_level: Severity,
    pub libseat: bool,

    // [session]
    pub session_max: u32,
    pub session_keyboard_control: bool,

    // [terminal]
    pub term: String,
    pub login: Vec<String>,
    pub reset_env: bool,
    pub scrollback: u32,
    pub backspace_sends_delete: bool,
    pub bell: bool,
    pub blink: bool,
    pub lock_timeout: u32,

    // [issue]
    pub issue: bool,
    /// None for the default search path
    pub issue_path: Option<Vec<String>>,

    // [asciicast]
    pub asciicast: Option<String>,
    pub asciicast_loop: bool,

    // [keyboard]
    pub xkb_model: Option<String>,
    pub xkb_layout: Option<String>,
    pub xkb_variant: Option<String>,
    pub xkb_options: Option<String>,
    pub xkb_keymap: Option<String>,
    pub xkb_compose_file: Option<String>,
    pub repeat_delay: u32,
    pub repeat_interval: u32,

    // [mouse]
    pub mouse: bool,
    pub natural_scrolling: bool,
    pub swap_buttons: bool,

    // [keys]
    pub keys: Keys,
    pub fbcon_vt_switch: bool,

    // [video]
    pub drm: bool,
    pub hwaccel: bool,
    pub gpus: Gpus,
    pub keep_mode: bool,
    pub multi_monitor: String,
    pub dpms_timeout: u32,
    pub software_cursor: bool,
    pub outputs: Vec<Output>,

    // [font]
    pub font_engine: Option<String>,
    pub font_name: String,
    pub font_size: u32,

    // [palette]
    /// None for the default palette
    pub palette: Option<String>,
    pub custom_palette: [[u8; 3]; TSM_COLOR_NUM],
}

/// The default TERM, when kmscon_conf_load_main() doesn't set it
pub const DEFAULT_TERM: &str = "kmscon";

impl Default for Config {
    fn default() -> Config {
        Config {
            vt: None,
            switchvt: true,
            oneshot: false,
            log_level: Severity::Notice,
            libseat: false,
            session_max: 50,
            session_keyboard_control: false,
            term: DEFAULT_TERM.into(),
            login: vec!["/bin/login".into(), "-p".into()],
            reset_env: true,
            scrollback: 1000,
            backspace_sends_delete: true,
            bell: false,
            blink: true,
            lock_timeout: 0,
            issue: true,
            issue_path: None,
            asciicast: None,
            asciicast_loop: false,
            xkb_model: None,
            xkb_layout: None,
            xkb_variant: None,
            xkb_options: None,
            xkb_keymap: None,
            xkb_compose_file: None,
            repeat_delay: 250,
            repeat_interval: 50,
            mouse: true,
            natural_scrolling: false,
            swap_buttons: false,
            keys: Keys::default(),
            fbcon_vt_switch: true,
            drm: true,
            hwaccel: false,
            gpus: Gpus::All,
            keep_mode: false,
            multi_monitor: "scaled".into(),
            dpms_timeout: 600,
            software_cursor: false,
            outputs: Vec::new(),
            font_engine: None,
            font_name: "monospace".into(),
            font_size: 0,
            palette: None,
            custom_palette: DEFAULT_PALETTE,
        }
    }
}

impl Config {
    /// The video mode set for an output
    pub fn mode(&self, gpu: &str, connector: &str) -> Option<Mode> {
        find_output(&self.outputs, gpu, connector, |o| o.mode.is_some()).and_then(|o| o.mode)
    }

    /// The rotation of an output, and whether it's enabled
    pub fn screen(&self, gpu: &str, connector: &str) -> (Rotation, bool) {
        find_output(&self.outputs, gpu, connector, |o| o.rotation.is_some() || o.enabled.is_some())
            .map_or((Rotation::Normal, true), |o| (o.rotation.unwrap_or(Rotation::Normal), o.enabled.unwrap_or(true)))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn output(gpu: Option<&str>, connector: Option<&str>, width: u32) -> Output {
        Output {
            gpu: gpu.map(Into::into),
            connector: connector.map(Into::into),
            mode: Some(Mode { width, height: 1, refresh_rate: 0 }),
            ..Output::default()
        }
    }

    #[test]
    fn output_matching() {
        let config = Config {
            outputs: vec![
                output(None, None, 1),
                output(Some("gpu0"), None, 2),
                output(None, Some("HDMI-1"), 3),
                output(Some("gpu0"), Some("HDMI-1"), 4),
                output(None, None, 5),
                Output { connector: Some("DP-1".into()), rotation: Some(Rotation::Left), ..Output::default() },
            ],
            ..Config::default()
        };
        let width = |gpu, connector| config.mode(gpu, connector).map(|m| m.width);
        assert_eq!(width("gpu0", "HDMI-1"), Some(4));
        assert_eq!(width("gpu1", "HDMI-1"), Some(3));
        assert_eq!(width("gpu0", "DP-1"), Some(2));
        assert_eq!(width("gpu1", "DP-1"), Some(1));
        assert_eq!(Config::default().mode("gpu0", "DP-1"), None);

        assert_eq!(config.screen("gpu1", "DP-1"), (Rotation::Left, true));
        assert_eq!(config.screen("gpu1", "HDMI-1"), (Rotation::Normal, true));
    }
}
