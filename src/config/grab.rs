// SPDX-License-Identifier: MIT
//
// kmscon - Keyboard shortcuts
//
// A shortcut is written as modifiers and a key, separated by "+", like
// "Ctrl+Logo+Right". The modifiers are case-insensitive, the key is an XKB
// keysym name, which is case-sensitive.

use std::ffi::{CStr, CString, c_char, c_int};

// The modifier masks of shl/misc.h
pub const SHIFT: u32 = 1 << 0;
pub const LOCK: u32 = 1 << 1;
pub const CONTROL: u32 = 1 << 2;
pub const ALT: u32 = 1 << 3;
pub const LOGO: u32 = 1 << 4;

const XKB_KEYSYM_CASE_INSENSITIVE: c_int = 1 << 0;

#[link(name = "xkbcommon")]
unsafe extern "C" {
    fn xkb_keysym_from_name(name: *const c_char, flags: c_int) -> u32;
    fn xkb_keysym_get_name(keysym: u32, buffer: *mut c_char, size: usize) -> c_int;
}

/// One shortcut: the modifiers, and the keysym of the key
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Shortcut {
    pub mods: u32,
    pub keysym: u32,
}

/// The shortcuts of an action, struct conf_grab for C. It can be empty, for
/// a disabled action.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Grab(pub Vec<Shortcut>);

impl Grab {
    pub fn new(shortcuts: &[(u32, u32)]) -> Grab {
        Grab(shortcuts.iter().map(|&(mods, keysym)| Shortcut { mods, keysym }).collect())
    }

    /// Returns true if a key press, with @mods and @syms, matches one of the
    /// shortcuts.
    pub fn matches(&self, mods: u32, syms: &[u32]) -> bool {
        self.0.iter().any(|s| s.mods == mods && syms == [s.keysym])
    }
}

fn modifier(name: &str) -> Option<u32> {
    Some(match name.to_ascii_lowercase().as_str() {
        "shift" => SHIFT,
        "lock" => LOCK,
        "ctrl" | "control" => CONTROL,
        "alt" => ALT,
        "logo" | "super" => LOGO,
        _ => return None,
    })
}

fn keysym_name(keysym: u32) -> String {
    let mut buf = [0 as c_char; 64];
    let len = unsafe { xkb_keysym_get_name(keysym, buf.as_mut_ptr(), buf.len()) };
    if len < 0 {
        return String::new();
    }
    // SAFETY: xkb_keysym_get_name() NUL-terminates the name
    unsafe { CStr::from_ptr(buf.as_ptr()) }.to_string_lossy().into_owned()
}

fn keysym(name: &str) -> Result<u32, String> {
    let cname = CString::new(name).map_err(|_| format!("invalid key '{name}'"))?;
    let keysym = unsafe { xkb_keysym_from_name(cname.as_ptr(), 0) };
    if keysym != 0 {
        return Ok(keysym);
    }
    match unsafe { xkb_keysym_from_name(cname.as_ptr(), XKB_KEYSYM_CASE_INSENSITIVE) } {
        0 => Err(format!("invalid key '{name}'")),
        keysym => {
            Err(format!("invalid key '{name}', did you mean '{}'? (keys are case-sensitive)", keysym_name(keysym)))
        }
    }
}

/// Parses a shortcut, like "Ctrl+Shift+c"
pub fn parse_shortcut(s: &str) -> Result<Shortcut, String> {
    let mut parts: Vec<&str> = s.split('+').map(str::trim).collect();
    let key = parts.pop().unwrap_or_default();
    if key.is_empty() {
        return Err(format!("missing key in shortcut '{s}' (use 'plus' for the + key)"));
    }
    let mut mods = 0;
    for part in parts {
        mods |= modifier(part).ok_or_else(|| format!("invalid modifier '{part}' in shortcut '{s}'"))?;
    }
    Ok(Shortcut { mods, keysym: keysym(key)? })
}

#[cfg(test)]
mod tests {
    use super::*;

    const XKB_KEY_C: u32 = 0x63;
    const XKB_KEY_PLUS: u32 = 0x2b;
    const XKB_KEY_RIGHT: u32 = 0xff53;

    #[test]
    fn shortcuts() {
        assert_eq!(parse_shortcut("c").unwrap(), Shortcut { mods: 0, keysym: XKB_KEY_C });
        assert_eq!(parse_shortcut("Ctrl+Shift+c").unwrap(), Shortcut { mods: CONTROL | SHIFT, keysym: XKB_KEY_C });
        assert_eq!(
            parse_shortcut(" ctrl + LOGO + Right ").unwrap(),
            Shortcut { mods: CONTROL | LOGO, keysym: XKB_KEY_RIGHT }
        );
        assert_eq!(parse_shortcut("Control+plus").unwrap(), Shortcut { mods: CONTROL, keysym: XKB_KEY_PLUS });
        assert_eq!(parse_shortcut("Super+Alt+Lock+c").unwrap().mods, LOGO | ALT | LOCK);
    }

    #[test]
    fn invalid_shortcuts() {
        assert!(parse_shortcut("").is_err());
        assert!(parse_shortcut("Ctrl+").is_err());
        assert!(parse_shortcut("Ctrl++").is_err());
        assert!(parse_shortcut("Hyper+c").unwrap_err().contains("invalid modifier 'Hyper'"));
        assert!(parse_shortcut("Ctrl+nokey").unwrap_err().contains("invalid key 'nokey'"));
        assert!(parse_shortcut("Ctrl+right").unwrap_err().contains("did you mean 'Right'"));
    }

    #[test]
    fn matches() {
        let grab = Grab::new(&[(CONTROL, XKB_KEY_PLUS), (CONTROL, XKB_KEY_C)]);
        assert!(grab.matches(CONTROL, &[XKB_KEY_PLUS]));
        assert!(grab.matches(CONTROL, &[XKB_KEY_C]));
        assert!(!grab.matches(CONTROL | SHIFT, &[XKB_KEY_C]));
        assert!(!grab.matches(CONTROL, &[XKB_KEY_RIGHT]));
        assert!(!grab.matches(CONTROL, &[XKB_KEY_C, XKB_KEY_C]));
        assert!(!grab.matches(CONTROL, &[]));
        assert!(!Grab::default().matches(0, &[XKB_KEY_C]));
    }
}
