// SPDX-License-Identifier: MIT
//
// kmscon - Command line
//
// Only a few options are on the command line, the ones the systemd units need,
// the rest is in kmscon.toml. The parsing follows getopt_long(): the options
// can be anywhere until "--", the long options can be abbreviated to a unique
// prefix, and the short options can be grouped, like -vl. Each boolean
// option also has a --no- form. An invalid option is reported and ignored.

use super::Config;
use crate::shl::log::Severity;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Opt {
    Help,
    Version,
    Verbose,
    Debug,
    Silent,
    Config,
    Vt,
    SwitchVt,
    Oneshot,
    Issue,
    Login,
}

struct Spec {
    long: &'static str,
    short: Option<char>,
    /// The option takes an argument
    arg: bool,
    opt: Opt,
}

const SPECS: [Spec; 11] = [
    Spec { long: "help", short: Some('h'), arg: false, opt: Opt::Help },
    Spec { long: "version", short: Some('V'), arg: false, opt: Opt::Version },
    Spec { long: "verbose", short: Some('v'), arg: false, opt: Opt::Verbose },
    Spec { long: "debug", short: None, arg: false, opt: Opt::Debug },
    Spec { long: "silent", short: None, arg: false, opt: Opt::Silent },
    Spec { long: "config", short: Some('c'), arg: true, opt: Opt::Config },
    Spec { long: "vt", short: None, arg: true, opt: Opt::Vt },
    Spec { long: "switchvt", short: None, arg: false, opt: Opt::SwitchVt },
    Spec { long: "oneshot", short: None, arg: false, opt: Opt::Oneshot },
    Spec { long: "issue", short: None, arg: false, opt: Opt::Issue },
    Spec { long: "login", short: Some('l'), arg: false, opt: Opt::Login },
];

/// The help of --help. @config_file is the default configuration file.
pub fn help(config_file: &str) -> String {
    format!(
        "\
Usage: kmscon [options] [--login -- <command> [<arguments>...]]

Options:
  -h, --help              Print this help and exit
  -V, --version           Print the version and exit, with the build options
                            if --verbose is given too
  -v, --verbose           Print info messages
      --debug             Print debug messages
      --silent            Print only warnings and errors
  -c, --config <file>     Configuration file
                            [{config_file}]
      --vt <vt>           VT to run on: a number, a name like tty2, or a
                            path [auto]
      --no-switchvt       Don't switch to the VT at startup
      --oneshot           Exit when the login process exits
      --no-issue          Don't show /etc/issue before the login prompt
  -l, --login             Run the command after \"--\" instead of the login
                            process of kmscon.toml

Each boolean option also has a --no- form.
All the other settings are in kmscon.toml, see kmscon.toml(5).
"
    )
}

/// The parsed command line
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Cli {
    pub help: bool,
    pub version: bool,
    pub verbose: bool,
    pub debug: bool,
    pub silent: bool,
    pub config: Option<String>,
    pub vt: Option<String>,
    pub switchvt: Option<bool>,
    pub oneshot: Option<bool>,
    pub issue: Option<bool>,
    pub login: Option<Vec<String>>,
}

/// The device path of --vt: "/dev/tty<n>" for a number, "/dev/<name>" for a
/// name, else the path as given.
fn vt_path(vt: &str) -> String {
    if !vt.is_empty()
        && vt.bytes().all(|c| c.is_ascii_digit())
        && let Ok(n) = vt.parse::<u32>()
    {
        return format!("/dev/tty{n}");
    }
    if vt.is_empty() || vt.starts_with('.') || vt.starts_with('/') { vt.to_owned() } else { format!("/dev/{vt}") }
}

impl Cli {
    /// Parses the command line, @args[0] is the program name. The errors are
    /// passed to @warn.
    pub fn parse(args: &[String], mut warn: impl FnMut(String)) -> Cli {
        let mut cli = Cli::default();
        let mut login = false;
        let mut positional = Vec::new();
        let mut i = 1;

        while i < args.len() {
            let arg = &args[i];
            i += 1;

            if arg == "--" {
                positional.extend_from_slice(&args[i..]);
                break;
            } else if let Some(long) = arg.strip_prefix("--") {
                let (name, value) = match long.split_once('=') {
                    Some((name, value)) => (name, Some(value.to_owned())),
                    None => (long, None),
                };
                let Some((spec, on)) = find_long(name, &mut warn) else {
                    continue;
                };
                let value = if spec.arg {
                    match value {
                        Some(value) => Some(value),
                        None if i < args.len() => {
                            i += 1;
                            Some(args[i - 1].clone())
                        }
                        None => {
                            warn(format!("missing argument for --{}, ignored", spec.long));
                            continue;
                        }
                    }
                } else if value.is_some() {
                    warn(format!("--{} doesn't take an argument, ignored", spec.long));
                    continue;
                } else {
                    None
                };
                cli.set(spec.opt, on, value, &mut login);
            } else if let Some(shorts) = arg.strip_prefix('-').filter(|s| !s.is_empty()) {
                for (pos, c) in shorts.char_indices() {
                    let Some(spec) = SPECS.iter().find(|s| s.short == Some(c)) else {
                        warn(format!("unknown option -{c}, ignored"));
                        continue;
                    };
                    if !spec.arg {
                        cli.set(spec.opt, true, None, &mut login);
                        continue;
                    }
                    // The argument is the rest of the group, or the next one
                    let rest = &shorts[pos + c.len_utf8()..];
                    if !rest.is_empty() {
                        cli.set(spec.opt, true, Some(rest.to_owned()), &mut login);
                    } else if i < args.len() {
                        i += 1;
                        cli.set(spec.opt, true, Some(args[i - 1].clone()), &mut login);
                    } else {
                        warn(format!("missing argument for -{c}, ignored"));
                    }
                    break;
                }
            } else {
                positional.push(arg.clone());
            }
        }

        if login {
            if positional.is_empty() {
                warn("--login needs a command after \"--\", ignored".into());
            } else {
                cli.login = Some(positional);
            }
        } else if !positional.is_empty() {
            warn(format!("unexpected arguments starting with '{}', ignored", positional[0]));
        }
        cli
    }

    fn set(&mut self, opt: Opt, on: bool, value: Option<String>, login: &mut bool) {
        match opt {
            Opt::Help => self.help = on,
            Opt::Version => self.version = on,
            Opt::Verbose => self.verbose = on,
            Opt::Debug => self.debug = on,
            Opt::Silent => self.silent = on,
            Opt::Config => self.config = value,
            Opt::Vt => self.vt = value,
            Opt::SwitchVt => self.switchvt = Some(on),
            Opt::Oneshot => self.oneshot = Some(on),
            Opt::Issue => self.issue = Some(on),
            Opt::Login => *login = on,
        }
    }

    /// The log level set by --silent, --debug or --verbose, in this order of
    /// precedence
    pub fn log_level(&self) -> Option<Severity> {
        if self.silent {
            Some(Severity::Warning)
        } else if self.debug {
            Some(Severity::Debug)
        } else if self.verbose {
            Some(Severity::Info)
        } else {
            None
        }
    }

    /// Applies the command line to @config. It overrides kmscon.toml.
    pub fn apply(&self, config: &mut Config) {
        if let Some(level) = self.log_level() {
            config.log_level = level;
        }
        if let Some(vt) = &self.vt {
            config.vt = Some(vt_path(vt));
        }
        if let Some(switchvt) = self.switchvt {
            config.switchvt = switchvt;
        }
        if let Some(oneshot) = self.oneshot {
            config.oneshot = oneshot;
        }
        if let Some(issue) = self.issue {
            config.issue = issue;
        }
        if let Some(login) = &self.login {
            config.login = login.clone();
        }
    }
}

/// Finds the long option @name, or its unique prefix. Returns the option, and
/// false for the --no- form.
fn find_long(name: &str, warn: &mut impl FnMut(String)) -> Option<(&'static Spec, bool)> {
    let mut names: Vec<(String, &'static Spec, bool)> = Vec::new();
    for spec in &SPECS {
        names.push((spec.long.to_owned(), spec, true));
        if !spec.arg {
            names.push((format!("no-{}", spec.long), spec, false));
        }
    }
    if let Some((_, spec, on)) = names.iter().find(|(n, _, _)| n == name) {
        return Some((spec, *on));
    }
    let matches: Vec<_> = names.iter().filter(|(n, _, _)| !name.is_empty() && n.starts_with(name)).collect();
    match matches.as_slice() {
        [(_, spec, on)] => Some((spec, *on)),
        [] => {
            warn(format!("unknown option --{name}, ignored"));
            None
        }
        _ => {
            let names: Vec<_> = matches.iter().map(|(n, _, _)| format!("--{n}")).collect();
            warn(format!("ambiguous option --{name} ({}), ignored", names.join(", ")));
            None
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn parse(args: &[&str]) -> (Cli, Vec<String>) {
        let args: Vec<String> = std::iter::once("kmscon").chain(args.iter().copied()).map(String::from).collect();
        let mut warnings = Vec::new();
        let cli = Cli::parse(&args, |w| warnings.push(w));
        (cli, warnings)
    }

    fn ok(args: &[&str]) -> Cli {
        let (cli, warnings) = parse(args);
        assert!(warnings.is_empty(), "{args:?}: {warnings:?}");
        cli
    }

    #[test]
    fn systemd_units() {
        let cli = ok(&["--vt=%I", "--no-switchvt"]);
        assert_eq!(cli.vt.as_deref(), Some("%I"));
        assert_eq!(cli.switchvt, Some(false));

        let cli =
            ok(&["--oneshot", "--no-issue", "--vt=tty1", "--login", "--", "systemd-tty-ask-password-agent", "--query"]);
        assert_eq!(cli.oneshot, Some(true));
        assert_eq!(cli.issue, Some(false));
        assert_eq!(cli.vt.as_deref(), Some("tty1"));
        assert_eq!(cli.login, Some(vec!["systemd-tty-ask-password-agent".into(), "--query".into()]));

        let mut config = Config::default();
        cli.apply(&mut config);
        assert_eq!(config.vt.as_deref(), Some("/dev/tty1"));
        assert!(config.oneshot && !config.issue && config.switchvt);
        assert_eq!(config.login, ["systemd-tty-ask-password-agent", "--query"]);
    }

    #[test]
    fn forms() {
        assert_eq!(ok(&["--config", "/a"]).config.as_deref(), Some("/a"));
        assert_eq!(ok(&["--config=/a"]).config.as_deref(), Some("/a"));
        assert_eq!(ok(&["-c", "/a"]).config.as_deref(), Some("/a"));
        assert_eq!(ok(&["-c/a"]).config.as_deref(), Some("/a"));
        assert_eq!(ok(&["-vc/a"]).config.as_deref(), Some("/a"));
        assert_eq!(ok(&["--config="]).config.as_deref(), Some(""));

        let cli = ok(&["-vV", "--debug", "--silent", "-h"]);
        assert!(cli.verbose && cli.version && cli.debug && cli.silent && cli.help);
        assert!(!ok(&["--verbose", "--no-verbose"]).verbose);

        // Unique prefixes
        assert_eq!(ok(&["--conf=/a"]).config.as_deref(), Some("/a"));
        assert_eq!(ok(&["--one"]).oneshot, Some(true));
        assert_eq!(ok(&["--no-sw"]).switchvt, Some(false));

        // The options can be after the login command, before "--"
        let cli = ok(&["--login", "/bin/sh", "--oneshot", "--", "-c", "--vt=2"]);
        assert_eq!(cli.login, Some(vec!["/bin/sh".into(), "-c".into(), "--vt=2".into()]));
        assert_eq!(cli.oneshot, Some(true));
        assert_eq!(cli.vt, None);
    }

    #[test]
    fn errors() {
        let (cli, w) = parse(&["--nope", "-x", "--s", "--vt"]);
        assert_eq!(cli, Cli::default());
        assert_eq!(
            w,
            [
                "unknown option --nope, ignored",
                "unknown option -x, ignored",
                "ambiguous option --s (--silent, --switchvt), ignored",
                "missing argument for --vt, ignored",
            ]
        );

        // An option argument can start with "-", as with getopt_long()
        assert_eq!(ok(&["--vt", "--help"]).vt.as_deref(), Some("--help"));

        let (_, w) = parse(&["--hel=1"]);
        assert_eq!(w, ["--help doesn't take an argument, ignored"]);

        let (cli, w) = parse(&["--login"]);
        assert_eq!(cli.login, None);
        assert_eq!(w, ["--login needs a command after \"--\", ignored"]);

        let (_, w) = parse(&["/bin/sh"]);
        assert_eq!(w, ["unexpected arguments starting with '/bin/sh', ignored"]);

        let (_, w) = parse(&["-c"]);
        assert_eq!(w, ["missing argument for -c, ignored"]);

        // Options removed from the command line, now in kmscon.toml
        let (_, w) = parse(&["--xkb-layout=fr", "--font-size", "20"]);
        assert_eq!(w[0], "unknown option --xkb-layout, ignored");
    }

    #[test]
    fn log_levels() {
        assert_eq!(ok(&[]).log_level(), None);
        assert_eq!(ok(&["-v"]).log_level(), Some(Severity::Info));
        assert_eq!(ok(&["-v", "--debug"]).log_level(), Some(Severity::Debug));
        assert_eq!(ok(&["--debug", "--silent"]).log_level(), Some(Severity::Warning));
    }

    #[test]
    fn vt_paths() {
        assert_eq!(vt_path("2"), "/dev/tty2");
        assert_eq!(vt_path("02"), "/dev/tty2");
        assert_eq!(vt_path("tty3"), "/dev/tty3");
        assert_eq!(vt_path("/dev/tty4"), "/dev/tty4");
        assert_eq!(vt_path("./tty"), "./tty");
        assert_eq!(vt_path(""), "");
        assert_eq!(vt_path("99999999999"), "/dev/99999999999");
    }
}
