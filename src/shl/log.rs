// SPDX-License-Identifier: MIT
//
// kmscon - Log/Debug Interface
//
// Copyright (c) 2011-2012 David Herrmann <dh.herrmann@googlemail.com>
//
// Writes log messages to stderr, one line per message:
//   [Severity: ][subsystem: ]message
// The severity is only printed for warnings and more severe messages.
// Messages less severe than the log level are discarded. By default the log
// level is Notice, so Info and Debug messages are disabled.
//
// Rust code uses the log_*! macros. C code uses log.h, whose printf-like
// functions are in log.c: stable Rust can't define variadic functions, so
// log.c formats the message and passes it to log_write().
//
// Each message is written to stderr with a single write(), so lines from
// several threads don't interleave.

// Not every log_*! macro is used yet.
#![allow(unused_macros)]

use std::ffi::{CStr, c_char, c_int};
use std::fmt;
use std::io::{self, Write};
use std::sync::atomic::{AtomicI32, Ordering};

/// The log severities, the same as the Linux kernel and systemd. The values
/// match enum log_severity in log.h.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(i32)]
pub enum Severity {
    Fatal = 0,
    Alert,
    Critical,
    Error,
    Warning,
    Notice,
    Info,
    Debug,
}

impl Severity {
    const ALL: [Severity; 8] = [
        Severity::Fatal,
        Severity::Alert,
        Severity::Critical,
        Severity::Error,
        Severity::Warning,
        Severity::Notice,
        Severity::Info,
        Severity::Debug,
    ];

    fn from_c(level: c_int) -> Option<Severity> {
        usize::try_from(level).ok().and_then(|i| Self::ALL.get(i).copied())
    }
}

static LEVEL: AtomicI32 = AtomicI32::new(Severity::Notice as i32);

/// Sets the log level: messages less severe than `level` are discarded.
pub fn set_level(level: Severity) {
    LEVEL.store(level as i32, Ordering::Relaxed);
}

/// Whether messages of severity `level` are written.
pub fn enabled(level: Severity) -> bool {
    level as i32 <= LEVEL.load(Ordering::Relaxed)
}

/// Builds the log line. A newline is appended, unless msg already ends with
/// one.
fn format_line(subs: Option<&[u8]>, msg: &[u8]) -> Vec<u8> {
    let mut line = Vec::with_capacity(msg.len() + 32);
    if let Some(subs) = subs {
        line.extend_from_slice(subs);
        line.extend_from_slice(b": ");
    }
    line.extend_from_slice(msg);
    if !msg.ends_with(b"\n") {
        line.push(b'\n');
    }
    line
}

/// Writes a message to the log. msg is raw bytes, as C strings may not be
/// UTF-8.
pub fn write(level: Severity, subs: Option<&[u8]>, msg: &[u8]) {
    if !enabled(level) {
        return;
    }
    // Nothing sensible can be done if stderr is closed or full.
    let _ = io::stderr().lock().write_all(&format_line(subs, msg));
}

/// Formats and writes a message to the log, the backend of the log_*!
/// macros. The message isn't formatted if `level` is disabled.
#[allow(dead_code)] // until the first Rust user of the macros
pub fn write_fmt(level: Severity, subs: Option<&str>, args: fmt::Arguments) {
    if !enabled(level) {
        return;
    }
    let msg = match args.as_str() {
        Some(s) => std::borrow::Cow::Borrowed(s),
        None => std::borrow::Cow::Owned(args.to_string()),
    };
    write(level, subs.map(str::as_bytes), msg.as_bytes());
}

/// Logs a message with the given severity. The subsystem is the
/// `LOG_SUBSYSTEM` constant (a `&str`) of the calling module, which must be
/// defined, like the LOG_SUBSYSTEM define in C:
///
/// ```ignore
/// const LOG_SUBSYSTEM: &str = "issue";
/// log_warn!("cannot read {}: {}", path.display(), err);
/// ```
macro_rules! log_printf {
    ($level:expr, $($arg:tt)+) => {
        $crate::shl::log::write_fmt($level, Some(LOG_SUBSYSTEM), format_args!($($arg)+))
    };
}

macro_rules! log_debug {
    ($($arg:tt)+) => { $crate::shl::log::log_printf!($crate::shl::log::Severity::Debug, $($arg)+) };
}
macro_rules! log_info {
    ($($arg:tt)+) => { $crate::shl::log::log_printf!($crate::shl::log::Severity::Info, $($arg)+) };
}
macro_rules! log_notice {
    ($($arg:tt)+) => { $crate::shl::log::log_printf!($crate::shl::log::Severity::Notice, $($arg)+) };
}
macro_rules! log_warn {
    ($($arg:tt)+) => { $crate::shl::log::log_printf!($crate::shl::log::Severity::Warning, $($arg)+) };
}
macro_rules! log_err {
    ($($arg:tt)+) => { $crate::shl::log::log_printf!($crate::shl::log::Severity::Error, $($arg)+) };
}
macro_rules! log_crit {
    ($($arg:tt)+) => { $crate::shl::log::log_printf!($crate::shl::log::Severity::Critical, $($arg)+) };
}
macro_rules! log_alert {
    ($($arg:tt)+) => { $crate::shl::log::log_printf!($crate::shl::log::Severity::Alert, $($arg)+) };
}
macro_rules! log_fatal {
    ($($arg:tt)+) => { $crate::shl::log::log_printf!($crate::shl::log::Severity::Fatal, $($arg)+) };
}

#[allow(unused_imports)]
pub(crate) use {log_alert, log_crit, log_debug, log_err, log_fatal, log_info, log_notice, log_printf, log_warn};

//
// C bindings, see log.h
//

/// Converts a nullable C string to bytes.
///
/// # Safety
/// s must be NULL or a valid NUL-terminated string.
unsafe fn c_bytes<'a>(s: *const c_char) -> Option<&'a [u8]> {
    // SAFETY: guaranteed by the caller
    (!s.is_null()).then(|| unsafe { CStr::from_ptr(s) }.to_bytes())
}

/// void log_set_level(enum log_severity level)
#[unsafe(no_mangle)]
pub extern "C" fn log_set_level(level: c_int) {
    if let Some(level) = Severity::from_c(level) {
        set_level(level);
    }
}

/// bool log_enabled(enum log_severity level)
#[unsafe(no_mangle)]
pub extern "C" fn log_enabled(level: c_int) -> bool {
    Severity::from_c(level).is_some_and(enabled)
}

/// void log_write(enum log_severity level, const char *subs, const char *msg)
///
/// Writes an already formatted message. subs may be NULL. Messages with an
/// invalid level are discarded.
///
/// # Safety
/// subs and msg must be NULL or valid NUL-terminated strings.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn log_write(level: c_int, subs: *const c_char, msg: *const c_char) {
    let Some(level) = Severity::from_c(level) else {
        return;
    };
    // SAFETY: guaranteed by the caller
    let (subs, msg) = unsafe { (c_bytes(subs), c_bytes(msg)) };
    write(level, subs, msg.unwrap_or_default());
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn line_format() {
        assert_eq!(format_line(Some(b"vt"), b"failed"), b"vt: failed\n");
        assert_eq!(format_line(None, b"x\n"), b"x\n");
        assert_eq!(format_line(Some(b"log"), b"hi"), b"log: hi\n");
        assert_eq!(format_line(None, b""), b"\n");
    }

    #[test]
    fn levels() {
        assert_eq!(Severity::from_c(0), Some(Severity::Fatal));
        assert_eq!(Severity::from_c(7), Some(Severity::Debug));
        assert_eq!(Severity::from_c(8), None);
        assert_eq!(Severity::from_c(-1), None);
        // the default level, the tests don't change it
        assert!(enabled(Severity::Notice));
        assert!(!enabled(Severity::Info));
        assert!(!log_enabled(8));
    }

    #[test]
    fn macros() {
        const LOG_SUBSYSTEM: &str = "test";
        log_notice!("notice {}", 1);
        log_debug!("not formatted {}", 2);
        log_printf!(Severity::Notice, "literal");
    }
}
