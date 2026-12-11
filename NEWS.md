= KMSCON Release News =

## CHANGES 11.0.0-rc.1
### Breaking changes
#### Configuration file
The configuration parser is rewritten in rust, and the configuration file is
now `/etc/kmscon/kmscon.toml`, in the TOML format. The old `kmscon.conf` and
`<seat>.seat.conf` files are no longer read, kmscon only prints a warning if
they are present. See `kmscon.toml(5)` and `scripts/etc/kmscon.toml.example`
to convert your configuration.

* The settings are grouped in tables, like `[keyboard]`, `[font]`, `[video]`
  or `[palette]`, and many are renamed, like `xkb-layout` which is now
  `layout` in `[keyboard]`.
* The keyboard shortcuts are in the `[keys]` table, and use a more readable
  format, like `"Ctrl+Shift+c"`. A shortcut can also be a list.
* The per-monitor `mode` and `screen` settings are replaced by
  `[[video.output]]` tables, with `gpu`, `connector`, `mode`, `rotation` and
  `enabled` settings.
* The settings of a VT are in `[vt.<number>]` tables, like `[vt.2]` for
  `/dev/tty2`, and the settings of a seat without VTs are in `[seat.<name>]`
  tables, in the same file. The old `seat0.seat.conf` applied to all the
  VTs is removed.
* Errors in the file are reported with their line number.

#### Command line
The command line only keeps a few options: `--help`, `--version`,
`--verbose`, `--debug`, `--silent`, `--config`, `--vt`, `--switchvt`,
`--oneshot`, `--issue` and `--login`. All the other settings, like
`--xkb-layout` or `--font-size`, are now only in the configuration file.
`--configdir` is replaced by `--config`, which takes the path of the
configuration file instead of its directory.

The test tools `test_input`, `test_vt` and `test_output` are removed.

#### Pango
The Pango text rendering has been removed. Use the freetype plugin instead.

#### Libtsm
Kmscon doesn't depends on the external libtsm.so anymore. Libtsm has been
converted to rust, and is now in src/tsm.

#### Rust
Some parts (libtsm, issue parsing, font blocks characters, config and command line parsing) of kmscon have been converted to rust, so you need a rust compiler, and a few rust crates to compile kmscon.

### New features
#### Lockscreen
Kmscon now has lockscreen support. So hitting `Logo` + `L` will lock the current terminal.
You can also set a timeout in kmscon.toml, so the terminal is automatically locked after a certain amount of inactivity. It's compatible with systemd's loginctl, so you can also use `loginctl lock-session` to lock the terminal.

#### Per VT configuration
The new kmscon.toml file can be used to configure each VT separately, so you can set different font/colors for tty1 and tty2.

#### Software cursor
The mouse cursor is now the same if the display supports hardware cursor plane or not.

#### Systemd-ask-password integration.
The systemd-ask-password integration allows kmscon to prompt the user for a password using systemd's ask-password service. This is mainly used for LUKS password at boot.

### Changes

* Feature: lockscreen support by @Knarfesque in https://github.com/kmscon/kmscon/pull/597
* render: make struct kmscon_text internal by @kdj0c in https://github.com/kmscon/kmscon/pull/622
* Drop use of libdir for /usr/lib/pam.d/ by @Vogtinator in https://github.com/kmscon/kmscon/pull/623
* Convert libtsm to rust, and link it statically with kmscon by @kdj0c in https://github.com/kmscon/kmscon/pull/612
* render: rename kmscon_text* to render* by @kdj0c in https://github.com/kmscon/kmscon/pull/629
* tsm: remove the Cell width field by @kdj0c in https://github.com/kmscon/kmscon/pull/630
* shl: dlist: return NULL from dlist_first/last() on an empty list by @kdj0c in https://github.com/kmscon/kmscon/pull/631
* Refactor the opengl renderer by @kdj0c in https://github.com/kmscon/kmscon/pull/633
* config: Add --fbcon-compat to enable fbcon shortcuts for VT switching. by @kdj0c in https://github.com/kmscon/kmscon/pull/636
* Systemd ask password by @kdj0c in https://github.com/kmscon/kmscon/pull/627
* Convert /etc/issue parsing to rust by @kdj0c in https://github.com/kmscon/kmscon/pull/637
* Emit unknown issue escapes as-is by @ISSOtm in https://github.com/kmscon/kmscon/pull/642
* input: Don't use refcount for awake by @kdj0c in https://github.com/kmscon/kmscon/pull/639
* drm: avoid assigning the same plane to multiple displays by @emirb in https://github.com/kmscon/kmscon/pull/641
* Add support for more box-drawing, diagonal and double line characters by @wvhulle in https://github.com/kmscon/kmscon/pull/646
* freetype: disable fontconfig home cache by @kdj0c in https://github.com/kmscon/kmscon/pull/649
* tsm: keep mouse tracking, motion and encoding modes independent by @kdj0c in https://github.com/kmscon/kmscon/pull/645
* monitor: pick up DRM cards from kernel uevents when no GPU is left by @wvhulle in https://github.com/kmscon/kmscon/pull/647
* docs: add openSUSE to setup instructions by @Avinesh in https://github.com/kmscon/kmscon/pull/652
* Cursor refactor by @kdj0c in https://github.com/kmscon/kmscon/pull/651
* drm3d: disable mesa shader cache by @kdj0c in https://github.com/kmscon/kmscon/pull/654
* Convert logger to rust, so it can now be called from rust and from C by @kdj0c in https://github.com/kmscon/kmscon/pull/653
* Drm3d cleanup by @kdj0c in https://github.com/kmscon/kmscon/pull/656
* font: convert the block elements to Rust by @kdj0c in https://github.com/kmscon/kmscon/pull/655
* Use toml format for kmscon configuration. by @kdj0c in https://github.com/kmscon/kmscon/pull/659
* drm: don't drop a frame when the atomic page flip is busy by @hegjon in https://github.com/kmscon/kmscon/pull/644
* input: handle natural scrolling in input_pointer.c by @kdj0c in https://github.com/kmscon/kmscon/pull/660
* add swap_buttons config option for left-handed mouse support by @warrenc5 in https://github.com/kmscon/kmscon/pull/658
* font: remove the deprecated pango font backend by @kdj0c in https://github.com/kmscon/kmscon/pull/661
* drm3d, seat, render: fix multi-GPU EGL context handling and display_clear by @Mshmaitelly in https://github.com/kmscon/kmscon/pull/662
* A few cleanup in seat.c by @kdj0c in https://github.com/kmscon/kmscon/pull/663
* build: reduce the kmscon binary size by @kdj0c in https://github.com/kmscon/kmscon/pull/664
* fix(drm): skip drmSetMaster when the fd is already master by @AshAmetrine in https://github.com/kmscon/kmscon/pull/666
* video/drm: check for error when dropping drm master by @1ace in https://github.com/kmscon/kmscon/pull/667
* fix(vt): resume libseat sessions without an explicit VT by @AshAmetrine in https://github.com/kmscon/kmscon/pull/668
* ask-password: fix systemd service and dracut script by @kdj0c in https://github.com/kmscon/kmscon/pull/665
* tsm: disable lto for doctest by @kdj0c in https://github.com/kmscon/kmscon/pull/670
* video/drm: skip non-desktop connectors by @rtylerdavis in https://github.com/kmscon/kmscon/pull/671

### New Contributors
* @Knarfesque made their first contribution in https://github.com/kmscon/kmscon/pull/597
* @ISSOtm made their first contribution in https://github.com/kmscon/kmscon/pull/642
* @emirb made their first contribution in https://github.com/kmscon/kmscon/pull/641
* @wvhulle made their first contribution in https://github.com/kmscon/kmscon/pull/646
* @Avinesh made their first contribution in https://github.com/kmscon/kmscon/pull/652
* @hegjon made their first contribution in https://github.com/kmscon/kmscon/pull/644
* @warrenc5 made their first contribution in https://github.com/kmscon/kmscon/pull/658
* @Mshmaitelly made their first contribution in https://github.com/kmscon/kmscon/pull/662
* @AshAmetrine made their first contribution in https://github.com/kmscon/kmscon/pull/666
* @rtylerdavis made their first contribution in https://github.com/kmscon/kmscon/pull/671

## CHANGES with 10.1.2
### Important Notes
This release aligns VT switching shortcuts with fbcon.
So now you can switch to a particular VT by pressing `Alt`+`Fx` or `Ctrl` + `Alt` + `Fx`. You can also switch to the
next or previous VT, by pressing `Alt` + `Right` or `Logo` + `Right` for the next VT, and `Alt` + `Left` or `Logo` + `Left` for the previous VT.

### Changes
* mailmap: deduplicate contributors with multiple email addresses by @1ace in https://github.com/kmscon/kmscon/pull/615
* font_freetype: fix heap corruption from per-font fontconfig setup by @tagoh in https://github.com/kmscon/kmscon/pull/618
* Handle F13-F24 keys, and allow to switch to next/previous VT by @kdj0c in https://github.com/kmscon/kmscon/pull/619
* input: share the XKB state between all keyboard devices by @pandhedge in https://github.com/kmscon/kmscon/pull/617
* uterm: Align VT switching shortcut to fbcon. by @kdj0c in https://github.com/kmscon/kmscon/pull/620

## New Contributors
* @pandhedge made their first contribution in https://github.com/kmscon/kmscon/pull/617

## CHANGES with 10.1.1
* seat: don't use VT_WAITACTIVE by @kdj0c in https://github.com/kmscon/kmscon/pull/603
* font_freetype: fallback to non-monospace fonts for uncovered languages by @tagoh in https://github.com/kmscon/kmscon/pull/598
* libseat: remove input open/close callback in case of error by @kdj0c in https://github.com/kmscon/kmscon/pull/605

## CHANGES with 10.1.0
### Important Notes
It's now possible to configure each monitor independantly, regarding
resolution, refresh rate, and rotation. So the "mode" configuration can
now be set multiple times, and have an optional prefix for GPU and
connector. The "rotation" is removed, and replaced with "screen" which
can also be specified multiple times.

### Changes
* systemd: prevent kmscon.service to run if /dev/tty0 is present by @kdj0c in https://github.com/kmscon/kmscon/pull/538
* vt_libseat: Fix build error due to logging changes by @kdj0c in https://github.com/kmscon/kmscon/pull/540
* workflows: build with libseat enabled by @kdj0c in https://github.com/kmscon/kmscon/pull/541
* drm_shared: Fix crash if a plane has no properties by @kdj0c in https://github.com/kmscon/kmscon/pull/543
* terminal: force screen redraw on seat switch by @kdj0c in https://github.com/kmscon/kmscon/pull/549
* seat: deactivate terminal and input, when going into background mode by @kdj0c in https://github.com/kmscon/kmscon/pull/548
* Term refactor by @kdj0c in https://github.com/kmscon/kmscon/pull/547
* uterm: treat platform display controllers as primary GPUs by @MarkusVolk in https://github.com/kmscon/kmscon/pull/551
* freetype: fix fallback font size. by @kdj0c in https://github.com/kmscon/kmscon/pull/552
* freetype: filter out non-monospace fonts completely by @tagoh in https://github.com/kmscon/kmscon/pull/553
* freetype: Fix memory leak when loading fallback font. by @kdj0c in https://github.com/kmscon/kmscon/pull/554
* Install pam config into /usr/lib/pam.d/ by @WhyNotHugo in https://github.com/kmscon/kmscon/pull/555
* terminal: don't wait for display before opening the pty by @kdj0c in https://github.com/kmscon/kmscon/pull/557
* freetype: retain compatibility with older Fontconfig headers by @jtollet in https://github.com/kmscon/kmscon/pull/558
* Small correctness fixes (psf, config, drm2d, drm3d) by @brunbjerg in https://github.com/kmscon/kmscon/pull/559
* config: show freetype as the default font engine in --help by @brunbjerg in https://github.com/kmscon/kmscon/pull/561
* libseat: fix activation and VT switching with seatd by @brunbjerg in https://github.com/kmscon/kmscon/pull/560
* bbulk: clear stale double_width flag on overflow cells by @parkky0331 in https://github.com/kmscon/kmscon/pull/568
* seat: Fix failure to wake the video device by @kdj0c in https://github.com/kmscon/kmscon/pull/564
* conf: Parse all command line arguments by @kdj0c in https://github.com/kmscon/kmscon/pull/563
* main: restore the previous vt when --switchvt is used. by @kdj0c in https://github.com/kmscon/kmscon/pull/569
* terminfo: add cursor shape change support to terminfo file by @shmerl in https://github.com/kmscon/kmscon/pull/572
* Seat refactor callback by @kdj0c in https://github.com/kmscon/kmscon/pull/570
* text: use Left One Eighth Block for vertical bar cursor by @shmerl in https://github.com/kmscon/kmscon/pull/573
* tests: freetype, abort test if no fonts are installed by @kdj0c in https://github.com/kmscon/kmscon/pull/574
* drm_shared: Clear overlay planes, too by @kbroulik in https://github.com/kmscon/kmscon/pull/575
* use calloc() instead of malloc() + memset() by @kdj0c in https://github.com/kmscon/kmscon/pull/576
* fbdev: fix don't close fbdev fd by @kdj0c in https://github.com/kmscon/kmscon/pull/579
* Better mode selection by @kdj0c in https://github.com/kmscon/kmscon/pull/542
* debug: improve debug logs by @kdj0c in https://github.com/kmscon/kmscon/pull/580
* terminal: print both pts and tty in the issue by @kdj0c in https://github.com/kmscon/kmscon/pull/585
* terminal: Ignore pointer events when in background. by @kdj0c in https://github.com/kmscon/kmscon/pull/583
* Freetype fix underscore not visible with DejaVu Sans Mono by @kdj0c in https://github.com/kmscon/kmscon/pull/584
* Fix interaction with seatd by @cnt0 in https://github.com/kmscon/kmscon/pull/578
* font: draw the unicode blocks 0x2580-0x259f directly by @kdj0c in https://github.com/kmscon/kmscon/pull/586
* psf: minor refactor by @kdj0c in https://github.com/kmscon/kmscon/pull/590
* fbdev: activate a display created while the video device is awake by @hosiet in https://github.com/kmscon/kmscon/pull/591
* fbdev: consume full-redraw requests after presenting a frame by @hosiet in https://github.com/kmscon/kmscon/pull/592
* terminal: If the font fails to load, retry with font_size of 16 by @kdj0c in https://github.com/kmscon/kmscon/pull/589
* Specify the `Tc`, `setrgbb` and `setrgbf` terminfo capabilities by @mavit in https://github.com/kmscon/kmscon/pull/593

## New Contributors
* @MarkusVolk made their first contribution in https://github.com/kmscon/kmscon/pull/551
* @tagoh made their first contribution in https://github.com/kmscon/kmscon/pull/553
* @WhyNotHugo made their first contribution in https://github.com/kmscon/kmscon/pull/555
* @brunbjerg made their first contribution in https://github.com/kmscon/kmscon/pull/559
* @parkky0331 made their first contribution in https://github.com/kmscon/kmscon/pull/568
* @shmerl made their first contribution in https://github.com/kmscon/kmscon/pull/572
* @kbroulik made their first contribution in https://github.com/kmscon/kmscon/pull/575
* @cnt0 made their first contribution in https://github.com/kmscon/kmscon/pull/578
* @mavit made their first contribution in https://github.com/kmscon/kmscon/pull/593

## CHANGES with 10.0.4
### Important Notes
* kmscon changed the default font size to 0, which means it will adjust the font size based on the monitors.
The font size is now the maximum height of the font cell in pixels. So if you have set `font-size` in your `kmscon.conf`,
it might be smaller with this new release, and you will need some adjustments.

### Changes
* drm_shared: Use legacy modesetting with vmwgfx driver by @kdj0c in https://github.com/kmscon/kmscon/pull/515
* Fix EBUSY error handling in pageflip by @kdj0c in https://github.com/kmscon/kmscon/pull/516
* Font refactor by @kdj0c in https://github.com/kmscon/kmscon/pull/519
* Implement `scaled` as a multi-monitor option by @DhruvaSambrani in https://github.com/kmscon/kmscon/pull/509
* cursor blinking rate feature by @fnnFox in https://github.com/kmscon/kmscon/pull/517
* Refactor dlist.h by @kdj0c in https://github.com/kmscon/kmscon/pull/520
* Feat/psf unicode table by @IHateGameDev in https://github.com/kmscon/kmscon/pull/510
* fix(psf font out): init width and height by @IHateGameDev in https://github.com/kmscon/kmscon/pull/525
* log: Simplify logging, remove timestamp, and level for notice and info. by @kdj0c in https://github.com/kmscon/kmscon/pull/523
* gltex: Add render dependency by @kdj0c in https://github.com/kmscon/kmscon/pull/527
* fix(gltex): kmscon_font dep by @IHateGameDev in https://github.com/kmscon/kmscon/pull/528
* Correct the wrong key sysmbols in the kmscon.conf.example by @suikan4github in https://github.com/kmscon/kmscon/pull/529
* drm_shared: Fix hotplug by @kdj0c in https://github.com/kmscon/kmscon/pull/530
* run kmsconvt@.service after systemd-vconsole-setup by @kdj0c in https://github.com/kmscon/kmscon/pull/532
* Default font size by @kdj0c in https://github.com/kmscon/kmscon/pull/531
* config: multi-monitor, default to scaled. by @kdj0c in https://github.com/kmscon/kmscon/pull/533
* build: Update libtsm dependency to v4.8.0 by @kdj0c in https://github.com/kmscon/kmscon/pull/534
* drm_shared: Add max retry to the wakeup timeout by @kdj0c in https://github.com/kmscon/kmscon/pull/535

### New Contributors
* @DhruvaSambrani made their first contribution in https://github.com/kmscon/kmscon/pull/509
* @fnnFox made their first contribution in https://github.com/kmscon/kmscon/pull/517
* @suikan4github made their first contribution in https://github.com/kmscon/kmscon/pull/529

## CHANGES with 10.0.3
* seat: Fix use after free in kmscon_seat_remove_video() by @kdj0c in https://github.com/kmscon/kmscon/pull/507
* Fix use-after-free crash in seat_go_foreground by @jgroman in https://github.com/kmscon/kmscon/pull/512
* seat: Fix NULL pointer dereference in seat_monitor_hotplug_dev by @jgroman in https://github.com/kmscon/kmscon/pull/513

### New Contributors
* @jgroman made their first contribution in https://github.com/kmscon/kmscon/pull/512

## CHANGES with 10.0.2
### Important Notes
* kmscon now supports network escape code for /etc/issue, so it's enabled again, and agetty is not used by default.
* kmscon now supports asciicast, to display an ascii animation before the login.
* kmscon can now use PC Screen Font format (That is used by the kernel and fbcon), but doesn't support unicode for that font yet.

### New features
* terminal: add asciicast playback by @jtollet in https://github.com/kmscon/kmscon/pull/448
* conf: Add a blink option by @kdj0c in https://github.com/kmscon/kmscon/pull/454
* docs: Add missing blink configuration option to kmscon.conf.example by @zwenna in https://github.com/kmscon/kmscon/pull/458
* drm: recover safely from failed atomic modesets by @jtollet in https://github.com/kmscon/kmscon/pull/460
* Update external links, use HTTPS where applicable by @zwenna in https://github.com/kmscon/kmscon/pull/462
* Updates to the COPYING file, mostly removing references to third party sources by @zwenna in https://github.com/kmscon/kmscon/pull/463
* Refactoring, misc and uterm by @kdj0c in https://github.com/kmscon/kmscon/pull/456
* Issue file: Handle networking with \4 \6 \a \A by @kdj0c in https://github.com/kmscon/kmscon/pull/466
* COPYING: include the OFL-1.1 license for unifont by @kdj0c in https://github.com/kmscon/kmscon/pull/467
* ci: enforce correct meson formatting by @1ace in https://github.com/kmscon/kmscon/pull/470
* misc fixes around libtsm by @1ace in https://github.com/kmscon/kmscon/pull/471
* issue: handle unavailable network addresses by @jtollet in https://github.com/kmscon/kmscon/pull/472
* issue: consume oversized escape parameters by @jtollet in https://github.com/kmscon/kmscon/pull/473
* Add an editorconfig file by @zwenna in https://github.com/kmscon/kmscon/pull/469
* tests/meson: fix formatting by @1ace in https://github.com/kmscon/kmscon/pull/480
* docs/meson: simplify man pages files names by @1ace in https://github.com/kmscon/kmscon/pull/479
* term: don't open pty when there are no screen by @kdj0c in https://github.com/kmscon/kmscon/pull/477
* Drop agetty, and use internal issue parser by default by @kdj0c in https://github.com/kmscon/kmscon/pull/482
* 8x16: Add scaling, bold and underline to 8x16 font by @kdj0c in https://github.com/kmscon/kmscon/pull/485
* seat: Fix segfault in uterm_monitor_set_dev_data() by @kdj0c in https://github.com/kmscon/kmscon/pull/478
* input: Fix mouse button order by @kdj0c in https://github.com/kmscon/kmscon/pull/486
* misc: Fix modifiers check for keyboard shortcut by @kdj0c in https://github.com/kmscon/kmscon/pull/492
* Add cursor style support by @kdj0c in https://github.com/kmscon/kmscon/pull/487
* bbulk: Fix mouse soft cursor by @kdj0c in https://github.com/kmscon/kmscon/pull/494
* bbulk: fix mouse software cursor when rotated. by @kdj0c in https://github.com/kmscon/kmscon/pull/495
* text: fix cursor outside of the screen by @kdj0c in https://github.com/kmscon/kmscon/pull/497
* freetype: Fix top if it may crop the glyph for bitmap fonts by @kdj0c in https://github.com/kmscon/kmscon/pull/498
* A few refactor in the video code. by @kdj0c in https://github.com/kmscon/kmscon/pull/496
* dbus: silence DBUS_ERROR_SERVICE_UNKNOWN errors by @perryprog in https://github.com/kmscon/kmscon/pull/499
* fix(msghdr initialization): avoid paddings by @IHateGameDev in https://github.com/kmscon/kmscon/pull/501
* Font psf backend by @IHateGameDev in https://github.com/kmscon/kmscon/pull/500
* fonts: use replacement char macro by @kdj0c in https://github.com/kmscon/kmscon/pull/502
* Remove stride in glyph buffer by @kdj0c in https://github.com/kmscon/kmscon/pull/503
* text: invert color for full block cursor by @kdj0c in https://github.com/kmscon/kmscon/pull/505

### New Contributors
* @zwenna made their first contribution in https://github.com/kmscon/kmscon/pull/458
* @perryprog made their first contribution in https://github.com/kmscon/kmscon/pull/499
* @IHateGameDev made their first contribution in https://github.com/kmscon/kmscon/pull/501

## CHANGES with 10.0.1
### Important Notes
* libseat has still some issues, so libseat support is not built by default. you need to add `-Dlibseat=enabled` to the meson configuration to enable it, and start with `--libseat`.
* kmscon built-in issue support is still lacking network escape code (\4 \6 \a \A), so the default is to use agetty. You can edit kmsconvt@tty, remove the `--login` option, and add `--issue` to use the built-in issue support.
* Dynamic keyboard layout support, kmscon listen to the locale1 dbus variables, and updates the keyboard layout accordingly. You can use `localectl set-keymap` to change the keyboard layout on the fly.

### What's Changed
* fix zlib cross-compiling errors by @aduskett in https://github.com/kmscon/kmscon/pull/402
* RFC: Update default issue search path with util-linux defaults by @Vogtinator in https://github.com/kmscon/kmscon/pull/408
* freetype: Enable light hinting by @Vogtinator in https://github.com/kmscon/kmscon/pull/412
* Add dbus support by @kdj0c in https://github.com/kmscon/kmscon/pull/409
* Refactor session management by @kdj0c in https://github.com/kmscon/kmscon/pull/416
* Remove trailing blank line in kmsconvt@.service.in by @e-Gyi-qO in https://github.com/kmscon/kmscon/pull/421
* Update keyboard layout by @kdj0c in https://github.com/kmscon/kmscon/pull/418
* Meson: Add an option to set the default $TERM environment variable by @kdj0c in https://github.com/kmscon/kmscon/pull/414
* seat: Fix seat startup in background by @kdj0c in https://github.com/kmscon/kmscon/pull/423
* Readme: Add some workaround informations by @kdj0c in https://github.com/kmscon/kmscon/pull/422
* Xkb read file by @kdj0c in https://github.com/kmscon/kmscon/pull/424
* dbus: Fix missing watchfd cleanup by @kdj0c in https://github.com/kmscon/kmscon/pull/426
* pty: Add --oneshot argument. by @kdj0c in https://github.com/kmscon/kmscon/pull/427
* freetype: center the glyph if it is bigger by @kdj0c in https://github.com/kmscon/kmscon/pull/430
* font: Use U+25a1 character when a glyph is not present by @kdj0c in https://github.com/kmscon/kmscon/pull/429
* Use new tsm_screen_draw2() API by @kdj0c in https://github.com/kmscon/kmscon/pull/431
* terminal: Add blink support by @kdj0c in https://github.com/kmscon/kmscon/pull/432
* input: ignore button repeat and other event by @kdj0c in https://github.com/kmscon/kmscon/pull/435
* terminfo: update with fixes from ncurses by @kdj0c in https://github.com/kmscon/kmscon/pull/436
* conf: Read config file when unknown command line arguments. by @kdj0c in https://github.com/kmscon/kmscon/pull/442
* Default no libseat by @kdj0c in https://github.com/kmscon/kmscon/pull/443
* Drawing refactor by @kdj0c in https://github.com/kmscon/kmscon/pull/441
* seat: deactivate terminal when going into dpms off by @kdj0c in https://github.com/kmscon/kmscon/pull/446
* Zoom in/out  with ctrl + mouse wheel by @kdj0c in https://github.com/kmscon/kmscon/pull/445
* service: Revert to agetty for showing issue. by @kdj0c in https://github.com/kmscon/kmscon/pull/444
* terminfo: don't use ansi+*** macro as they may not be present by @kdj0c in https://github.com/kmscon/kmscon/pull/447
* issue: implement uapi masking by @kdj0c in https://github.com/kmscon/kmscon/pull/449

### New Contributors
* @Vogtinator made their first contribution in https://github.com/kmscon/kmscon/pull/408
* @e-Gyi-qO made their first contribution in https://github.com/kmscon/kmscon/pull/421

## CHANGES with 10.0.0
### Important Notes
* Kmscon now uses libseat by default. If you don't want to use libseat, you can build kmscon with `meson setup -Dlibseat=disabled` or start kmscon with `--no-libseat`.
* If you use systemd-logind or elogind, make sure to have a correct PAM configuration, or kmscon won't start.
* The --listen argument, which allowed kmscon to automatically start sessions on new seats has been removed. It doesn't integrate with libseat, it also means multiple session for multiple users will share the same kmscon process, which can be problematic, and it's too complex to maintain.
* The --seats argument has been dropped, libseat doesn't allow to specify which seat to use.
* For an emergency rescue shell, use `--no-libseat`, or use the noop backend with `LIBSEAT_BACKEND=noop kmscon`

### CHANGES
* drm: clear cursor plane before dropping master by @awsms in https://github.com/kmscon/kmscon/pull/370
* seat: correctly free the dpms timer by @kdj0c in https://github.com/kmscon/kmscon/pull/372
* Prepare libseat by @kdj0c in https://github.com/kmscon/kmscon/pull/371
* freetype: Handle bitmap font with variable width by @kdj0c in https://github.com/kmscon/kmscon/pull/374
* readme: Update with freetype font rendering by @kdj0c in https://github.com/kmscon/kmscon/pull/375
* issue: Correctly handle \e with color code by @kdj0c in https://github.com/kmscon/kmscon/pull/377
* hw_cursor: Add thickness to the generated cursor image by @kdj0c in https://github.com/kmscon/kmscon/pull/379
* Refactor for libseat by @kdj0c in https://github.com/kmscon/kmscon/pull/376
* Refactor, reorganize the code in subdirectories by @kdj0c in https://github.com/kmscon/kmscon/pull/380
* input: Add natural scrolling option to configuration by @mscaletjlb in https://github.com/kmscon/kmscon/pull/381
* Uterm vt remove target by @kdj0c in https://github.com/kmscon/kmscon/pull/383
* Update .gitignore by @kdj0c in https://github.com/kmscon/kmscon/pull/384
* launch-gui: add a small delay before running the command. by @kdj0c in https://github.com/kmscon/kmscon/pull/385
* Refactor: move video device handling to kmscon_seat. by @kdj0c in https://github.com/kmscon/kmscon/pull/386
* seat: Fix missing monitor video data by @kdj0c in https://github.com/kmscon/kmscon/pull/390
* Libseat vt by @kdj0c in https://github.com/kmscon/kmscon/pull/387
* Add a terminfo file. by @kdj0c in https://github.com/kmscon/kmscon/pull/392
* Remove listen mode, and --seats argument. by @kdj0c in https://github.com/kmscon/kmscon/pull/394
* bbulk: Fix a glitch with double width glyph by @kdj0c in https://github.com/kmscon/kmscon/pull/396
* terminal: change COLORTERM default to truecolor by @kdj0c in https://github.com/kmscon/kmscon/pull/398
* Refactoring by @kdj0c in https://github.com/kmscon/kmscon/pull/395
* Fix dpms off by @kdj0c in https://github.com/kmscon/kmscon/pull/399
* terminal: Free selection buffer on exit by @kdj0c in https://github.com/kmscon/kmscon/pull/400

### New Contributors
* @awsms made their first contribution in https://github.com/kmscon/kmscon/pull/370
* @mscaletjlb made their first contribution in https://github.com/kmscon/kmscon/pull/381
* @WhyNotHugo made their first contribution in https://github.com/kmscon/kmscon/pull/387

## CHANGES with 9.3.5
* shl_lru: fix build error on i686 by @kdj0c in https://github.com/kmscon/kmscon/pull/363
* Fix leaks by @kdj0c in https://github.com/kmscon/kmscon/pull/364
* cursor: Fix hardware cursor on VM by @kdj0c in https://github.com/kmscon/kmscon/pull/366
* dpms: Set default timeout to 10min by @kdj0c in https://github.com/kmscon/kmscon/pull/367

## CHANGES with 9.3.4
* unifont: fix build on i686 by @kdj0c in https://github.com/kmscon/kmscon/pull/323
* fix: change default value of `term` to linux in the example config by @mikelei8291 in https://github.com/kmscon/kmscon/pull/324
* man: fix kmscon.conf.5 manpage by @kdj0c in https://github.com/kmscon/kmscon/pull/329
* Center the terminal on the screen by @kdj0c in https://github.com/kmscon/kmscon/pull/328
* Fixed: cursor jumping when touchpad clicked by @ken-morel in https://github.com/kmscon/kmscon/pull/333
* Rename fill to clear by @kdj0c in https://github.com/kmscon/kmscon/pull/331
* Fix touchpad offset calculation by @ken-morel in https://github.com/kmscon/kmscon/pull/336
* Memfixes by @kdj0c in https://github.com/kmscon/kmscon/pull/338
* font_8x16: move font data to binary file by @kdj0c in https://github.com/kmscon/kmscon/pull/335
* Fix high-risk memory safety and undefined behavior bugs by @aruiz in https://github.com/kmscon/kmscon/pull/337
* hardware cursor plane support and software pointer rework by @aruiz in https://github.com/kmscon/kmscon/pull/342
* Simplify font engine by @kdj0c in https://github.com/kmscon/kmscon/pull/341
* freetype: Fix fallback when no font has the glyph by @kdj0c in https://github.com/kmscon/kmscon/pull/345
* terminal: display /etc/issue before login prompt by @aruiz in https://github.com/kmscon/kmscon/pull/344
* Add an LRU hashtable, and use it for glyphs by @kdj0c in https://github.com/kmscon/kmscon/pull/349
* systemd: start login instead of agetty by @kdj0c in https://github.com/kmscon/kmscon/pull/350
* drm: Use cursor plane hotspot for Virtual GPU by @kdj0c in https://github.com/kmscon/kmscon/pull/351
* conf: Fix soft-cursor option by @kdj0c in https://github.com/kmscon/kmscon/pull/355
* gltex: Fix offset to avoid blur by @kdj0c in https://github.com/kmscon/kmscon/pull/353
* hw_cursor: Set offset by @kdj0c in https://github.com/kmscon/kmscon/pull/356
* Hw cursor rotation by @kdj0c in https://github.com/kmscon/kmscon/pull/357
* Add bell and keyboard LED support by @aruiz in https://github.com/kmscon/kmscon/pull/339
* docs: Add missing bell configuration option to kmscon.conf.example by @kdj0c in https://github.com/kmscon/kmscon/pull/359
* font: remove the dpi option by @kdj0c in https://github.com/kmscon/kmscon/pull/360
* Font freetype default by @kdj0c in https://github.com/kmscon/kmscon/pull/358
* multi-monitor: Add an option to use only the largest monitor. by @kdj0c in https://github.com/kmscon/kmscon/pull/361

## New Contributors
* @mikelei8291 made their first contribution in https://github.com/kmscon/kmscon/pull/324
* @ken-morel made their first contribution in https://github.com/kmscon/kmscon/pull/333
* @aruiz made their first contribution in https://github.com/kmscon/kmscon/pull/337

**Full Changelog**: https://github.com/kmscon/kmscon/compare/v9.3.3...v9.3.4
## CHANGES with 9.3.3
* New features:
  - font: Add a fontconfig/freetype2 renderer by @kdj0c in https://github.com/kmscon/kmscon/pull/287
  - freetype: Add glyph fallback support by @kdj0c in https://github.com/kmscon/kmscon/pull/308
  - Freetype cache by @kdj0c in https://github.com/kmscon/kmscon/pull/314
  - Unifont: compress the font data with zlib by @kdj0c in https://github.com/kmscon/kmscon/pull/321

* Bug fixes:
  - terminal: mark displays dirty on session activate by @michaelburch in https://github.com/kmscon/kmscon/pull/291
  - Fix use after free in bbulk_unset() by @kdj0c in https://github.com/kmscon/kmscon/pull/298
  - unifont: Fix sparse search by @kdj0c in https://github.com/kmscon/kmscon/pull/302
  - Cleanup the log module by @kdj0c in https://github.com/kmscon/kmscon/pull/299
  - Refactor font and redraw by @kdj0c in https://github.com/kmscon/kmscon/pull/303
  - conf: Allow to zoom in with ctrl+= and ctrl++ by @kdj0c in https://github.com/kmscon/kmscon/pull/305
  - drm: take drm_master before looking for connector/display by @kdj0c in https://github.com/kmscon/kmscon/pull/304
  - conf:  Allow to rotate with <logo>+= and <logo>++ by @kdj0c in https://github.com/kmscon/kmscon/pull/306
  - unifont: fix lookup_block() infinite loop by @kdj0c in https://github.com/kmscon/kmscon/pull/307
  - input: fix stuck modifiers on VT re-entry by @valentinradu in https://github.com/kmscon/kmscon/pull/293
  - text_bbulk: initialize x1 and y1 to fix -Werror=maybe-uninitialized by @OscarAC in https://github.com/kmscon/kmscon/pull/311
  - input_uxkb: fix wrong cur_bit size by @kdj0c in https://github.com/kmscon/kmscon/pull/312
  - Fix two simple memory leaks by @kdj0c in https://github.com/kmscon/kmscon/pull/313
  - Cleanup by @kdj0c in https://github.com/kmscon/kmscon/pull/310
  - Improved error messages around configuring to build documentation by @opensiriusfox in https://github.com/kmscon/kmscon/pull/297
  - Add blocks to unicode-test, and a simple checkattr.sh script by @kdj0c in https://github.com/kmscon/kmscon/pull/317
  - input_uxkb: Clear xkb_state on wake-up by @kdj0c in https://github.com/kmscon/kmscon/pull/315
  - manpage: fix a typo by @kdj0c in https://github.com/kmscon/kmscon/pull/319

## New Contributors
* @michaelburch made their first contribution in https://github.com/kmscon/kmscon/pull/291
* @valentinradu made their first contribution in https://github.com/kmscon/kmscon/pull/293
* @OscarAC made their first contribution in https://github.com/kmscon/kmscon/pull/311
* @opensiriusfox made their first contribution in https://github.com/kmscon/kmscon/pull/297

**Full Changelog**: https://github.com/kmscon/kmscon/compare/v9.3.2...v9.3.3


## CHANGES WITH 9.3.2
* New features:
  - Unifont scale by @kdj0c in https://github.com/kmscon/kmscon/pull/275

* Bug fixes:
  - bbulk: fix using unitialized memory. by @kdj0c in https://github.com/kmscon/kmscon/pull/272
  - genunifont: Fix memory leak by @kdj0c in https://github.com/kmscon/kmscon/pull/274
  - docs: move kmscon.conf to section 5 of the man pages by @1ace in https://github.com/kmscon/kmscon/pull/281
  - meson: add subproject fallback for libtsm by @1ace in https://github.com/kmscon/kmscon/pull/244
  - Pango: Add default monospace font fallback by @kdj0c in https://github.com/kmscon/kmscon/pull/278
  - Change default TERM to linux by @kdj0c in https://github.com/kmscon/kmscon/pull/280
  - bbulk: Fix if a font has a single-width glyph for a double-width char by @kdj0c in https://github.com/kmscon/kmscon/pull/283

## New Contributors
* @1ace made their first contribution in https://github.com/kmscon/kmscon/pull/281

**Full Changelog**: https://github.com/kmscon/kmscon/compare/v9.3.1...v9.3.2


## CHANGES WITH 9.3.1
* Bug fixes:
  - Fix build on i686 by @kdj0c in https://github.com/kmscon/kmscon/pull/242
  - conf: Fix help text formatting and typos by @jtollet in https://github.com/kmscon/kmscon/pull/247
  - conf: Add --version/-V command-line option by @jtollet in https://github.com/kmscon/kmscon/pull/243
  - units: drop unnecessary templating of units by @keszybz in https://github.com/kmscon/kmscon/pull/246
  - units: fill out [Install] section by @keszybz in https://github.com/kmscon/kmscon/pull/245
  - start script: get local from localectl too by @kdj0c in https://github.com/kmscon/kmscon/pull/252
  - agetty: Add -8 arguments to accept full 8-bits characters by @kdj0c in https://github.com/kmscon/kmscon/pull/261
  - Read /proc/sys/kernel/ctrl-alt-del for reboot behavior by @jtollet in https://github.com/kmscon/kmscon/pull/264
  - drm: Fix black screen when switching back to kmscon by @kdj0c in https://github.com/kmscon/kmscon/pull/266
  - unifont: use sparse table, to be able to use codepoints after 0xFFFF by @kdj0c in https://github.com/kmscon/kmscon/pull/265
  - unifont: Add bold and underline support by @kdj0c in https://github.com/kmscon/kmscon/pull/267
  - Only take drm master if needed by @kdj0c in https://github.com/kmscon/kmscon/pull/269

## New Contributors
* @keszybz made their first contribution in https://github.com/kmscon/kmscon/pull/246

**Full Changelog**: https://github.com/kmscon/kmscon/compare/v9.3.0...v9.3.1


## CHANGES WITH 9.3.0
* New features:
  - Enable mouse support by default by @kdj0c in https://github.com/kmscon/kmscon/pull/175
  - Add --grab-reboot option to trigger system reboot via keyboard shortcut by @jtollet in https://github.com/kmscon/kmscon/pull/176
  - Add drm atomic modeset support by @kdj0c in https://github.com/kmscon/kmscon/pull/184
  - Bbulk damage by @kdj0c in https://github.com/kmscon/kmscon/pull/185
  - Add DPMS screen timeout feature by @jtollet in https://github.com/kmscon/kmscon/pull/212
  - Add FB_DAMAGE_CLIPS support to bbulk renderer by @kdj0c in https://github.com/kmscon/kmscon/pull/210
  - bracketed paste by @kdj0c in https://github.com/kmscon/kmscon/pull/218

* Bug fixes:
  - Fix TERM when launched with agetty by @kdj0c in https://github.com/kmscon/kmscon/pull/160
  - Remove bashism in kmscon-launch-gui.sh by @aruhier in https://github.com/kmscon/kmscon/pull/161
  - Format the code with clang-format by @kdj0c in https://github.com/kmscon/kmscon/pull/159
  - More extensive kmscon-launch-gui.sh tweaks, inotifywait by @Vladimir-csp in https://github.com/kmscon/kmscon/pull/163
  - Rework display and video by @kdj0c in https://github.com/kmscon/kmscon/pull/165
  - Convert backspace delete to a runtime option, and enable it. by @kdj0c in https://github.com/kmscon/kmscon/pull/172
  - Update drm api by @kdj0c in https://github.com/kmscon/kmscon/pull/173
  - Forward mouse wheel events to applications in mouse tracking mode by @jtollet in https://github.com/kmscon/kmscon/pull/178
  - Don't print function/file for log_notice by @kdj0c in https://github.com/kmscon/kmscon/pull/182
  - Reset selection on key press, or wheel up/down by @kdj0c in https://github.com/kmscon/kmscon/pull/183
  - Fix mouse when using multiple monitor. by @kdj0c in https://github.com/kmscon/kmscon/pull/181
  - logind: doesn't monitor seats if started with VT by @kdj0c in https://github.com/kmscon/kmscon/pull/171
  - Fix typo in kmscon.conf by @howl in https://github.com/kmscon/kmscon/pull/196
  - Fix typo in kmscon.1 by @hosiet in https://github.com/kmscon/kmscon/pull/199
  - Prepare atomic modesetting by @kdj0c in https://github.com/kmscon/kmscon/pull/179
  - Add grab-reboot option to example config file by @jtollet in https://github.com/kmscon/kmscon/pull/202
  - bbulk: Fix cell under the cursor. by @kdj0c in https://github.com/kmscon/kmscon/pull/203
  - Fix mouse selection can crash kmscon by @kdj0c in https://github.com/kmscon/kmscon/pull/204
  - text: add default attribute to prepare() by @kdj0c in https://github.com/kmscon/kmscon/pull/207
  - Avoid overwriting `kmscon.conf` (#209) by @ruby-R53 in https://github.com/kmscon/kmscon/pull/211
  - Fix mouse drag tracking in terminal applications by @jtollet in https://github.com/kmscon/kmscon/pull/214
  - Don't warn on pageflip failed on -EBUSY by @kdj0c in https://github.com/kmscon/kmscon/pull/216
  - kmscon launcher script: redirect dbus-send errors to /dev/null by @kdj0c in https://github.com/kmscon/kmscon/pull/217
  - terminal: fix paste with empty copy by @kdj0c in https://github.com/kmscon/kmscon/pull/224
  - kmscon_conf.c: Fix llvm compilation failure by @aduskett in https://github.com/kmscon/kmscon/pull/225
  - Remove render-engine configuration by @kdj0c in https://github.com/kmscon/kmscon/pull/220
  - drm: Fix when no display is connected at startup by @kdj0c in https://github.com/kmscon/kmscon/pull/222
  - Fix DPMS timer not resetting when display activates by @jtollet in https://github.com/kmscon/kmscon/pull/233
  - README.md: fix the kms.conf link by @schdie in https://github.com/kmscon/kmscon/pull/231
  - Unifont font_unifont_data.hex => 17.0.3 hex. by @satmandu in https://github.com/kmscon/kmscon/pull/228
  - Better touchscreen support by @kdj0c in https://github.com/kmscon/kmscon/pull/223
  - drm: Add legacy modesetting fallback support. by @kdj0c in https://github.com/kmscon/kmscon/pull/234
  - Fix XDG_VTNR not set: by @kdj0c in https://github.com/kmscon/kmscon/pull/237
  - conf: ignore unknown options by @kdj0c in https://github.com/kmscon/kmscon/pull/240

## New Contributors
* @aruhier made their first contribution in https://github.com/kmscon/kmscon/pull/161
* @Vladimir-csp made their first contribution in https://github.com/kmscon/kmscon/pull/163
* @jtollet made their first contribution in https://github.com/kmscon/kmscon/pull/176
* @howl made their first contribution in https://github.com/kmscon/kmscon/pull/196
* @hosiet made their first contribution in https://github.com/kmscon/kmscon/pull/199
* @ruby-R53 made their first contribution in https://github.com/kmscon/kmscon/pull/211
* @aduskett made their first contribution in https://github.com/kmscon/kmscon/pull/225
* @schdie made their first contribution in https://github.com/kmscon/kmscon/pull/231
* @satmandu made their first contribution in https://github.com/kmscon/kmscon/pull/228

**Full Changelog**: https://github.com/kmscon/kmscon/compare/v9.2.1...v9.3.0

## CHANGES WITH 9.2.1
	* Bug fixes:
		- Remove release github workflow @kdj0c in https://github.com/kmscon/kmscon/pull/155
		- Fix kmscon version @kdj0c in https://github.com/kmscon/kmscon/pull/158

## CHANGES WITH 9.2.0
	* New features!
		- Add kmscon-launch-gui to start gui from kmscon @kdj0c in https://github.com/Aetf/kmscon/pull/118
		- Add retry count and retry time to login program by @michael-oberpriller in https://github.com/Aetf/kmscon/pull/134
		- Add rotation support by @kdj0c in https://github.com/Aetf/kmscon/pull/147
		- Add mouse support by @kdj0c in https://github.com/Aetf/kmscon/pull/149
		- Double width overflow support by @michael-oberpriller in https://github.com/Aetf/kmscon/pull/135

	* Bug fixes
		- Fix build of conf.c with xkbcommon by @kdj0c in https://github.com/Aetf/kmscon/pull/116
		- Add basic CI for all pull request by @kdj0c in https://github.com/Aetf/kmscon/pull/117
		- github-ci: update package list before installing by @kdj0c in https://github.com/Aetf/kmscon/pull/119
		- Hide hardware cursor on vt switching by @michael-oberpriller in https://github.com/Aetf/kmscon/pull/123
		- Fix github CI, after renaming develop to main by @kdj0c in https://github.com/Aetf/kmscon/pull/127
		- Make sure the main thread gets SIGCHLD by @Vogtinator in https://github.com/Aetf/kmscon/pull/106
		- Revert hup workaround by @kdj0c in https://github.com/Aetf/kmscon/pull/126
		- Readme: add systemd-dev requirement on debian systems by @kdj0c in https://github.com/Aetf/kmscon/pull/128
		- Remove custom SELinux module by @Vogtinator in https://github.com/Aetf/kmscon/pull/130
		- Add a man-page for the kmscon.conf file. by @kdj0c in https://github.com/Aetf/kmscon/pull/131
		- Disable session-control when running with real VTs by @michael-oberpriller in https://github.com/Aetf/kmscon/pull/137
		- Pango: use font cache to check if the font overflows by @kdj0c in https://github.com/Aetf/kmscon/pull/141
		- Pango: align stride to 4 bytes by @kdj0c in https://github.com/Aetf/kmscon/pull/142
		- Update CI as libtsm has switched to meson by @kdj0c in https://github.com/Aetf/kmscon/pull/144
		- Fix character overflow with JetBrainsMono Nerd Font Mono by @kdj0c in https://github.com/Aetf/kmscon/pull/146
		- kmscon-launch-gui: don't use eval by @martinetd in https://github.com/Aetf/kmscon/pull/156
		- Add a default kmscon.conf in /etc by @kdj0c in https://github.com/Aetf/kmscon/pull/154
		- Build video_drm3d as a module by @kdj0c in https://github.com/Aetf/kmscon/pull/153
		- Fix kmscon using 100% CPU when trying to read systemd seats configuration by @kdj0c in https://github.com/Aetf/kmscon/pull/157
		- Set env variable KMS_START_SCRIPT  and TERM_SESSION_TYPE by @kdj0c in https://github.com/Aetf/kmscon/pull/160
		- print backends by @kdj0c in https://github.com/Aetf/kmscon/pull/165
		- Remove the pixman renderer by @kdj0c in https://github.com/Aetf/kmscon/pull/163
		- Remove bblit renderer, and make bbulk built-ins by @kdj0c in https://github.com/Aetf/kmscon/pull/166
		- Update Readme.md after moving back to github/kmscon/kmscon by @kdj0c https://github.com/kmscon/kmscon/pull/152
		-  Remove render timing by @kdj0c https://github.com/kmscon/kmscon/pull/153
		- Fix typo in README.md by @kdj0c https://github.com/kmscon/kmscon/pull/154

## New Contributors
- @martinetd made their first contribution in https://github.com/Aetf/kmscon/pull/156

**Full Changelog**: https://github.com/kmscon/kmscon/compare/v9.1.0...v9.2.0


CHANGES WITH 9.1.0:
	* New features!
	    - Add selinux permissions (#109)
	    - Add argument to set the resolution (#71)
	    - Use current KMS videomode by default (#66)
	    - Add elogind support (#67)
	    - Allow quoting to preserve spaces in the login option in config file (#59)
	    - Make code sent by backspace key configurable (#55)

	* Bug fixes
	    - Fix running with simpledrm
	    - Fix default x11 keyboard layout
	    - Fix the login shell not restarting
	    - Fix systemd unit file

	* Update unifont to 16.0.01

CHANGES WITH 9.0.0:
	* Modernized build system from autotools to meson.

	* Note that many features rely on newer version of libtsm,
	  thus we now requires libtsm >= 4.0.0 from the maintained fork at
	  https://github.com/Aetf/libtsm.

	* New features!
	    - Custom palette support (#39)
	    - Compose (dead-key) support (#36)
	    - 24bit fbdev support (#8)
	    - Detect XKB layout from localed (#7)
	    - Underline and italic font (#3)

	* Bug fixes
	    - Fixed thin pixel lines at some screen edges (dac3c31b9e78ab28545caf88cbd8105a8c62052e)
	    - Fixed many undefined behaviors and other minor bugs
	    - Modernized codebase by moving away from deprecated symbols

	* Many small fixes to documentation.

CHANGES WITH 8:
	* Several build-tools changes. Please adjust your build-scripts
	  accoringly:
	    - xz instead of bz2 tarballs
	    - tarballs moved to: www.freedesktop.org/software/kmscon/releases
	    - linking with ld.gold now supported
	    - libtsm was extracted into a separate library, available at:
	        www.freedesktop.org/wiki/Software/kmscon/libtsm
	    - Several dependencies are mandatory now. See README.
	    - --prefix=/usr is no longer the default. You need to pass it
	      yourself!

	* Removed wlterm. A GTK+ variant of wlterm is now available at:
	    www.freedesktop.org/wiki/Software/kmscon/wlterm

	* Removed uvtd and uvt. They were unused.

	* Removed cdev-sessions

	* Removed freetype2 font-backend

	* Removed cairo text renderer

	* eloop and uterm are now linked statically

	* Dynamic font resizing is now supported. Use ctrl+'+' and ctrl+'-' as
	  default shortcuts to resize your font on-the-fly.

	* Lots of bug-fixes!

CHANGES WITH 7:
	* TSM, font and text subsystems have been extended to support
	  multi-width fonts (via wcwidth(3)). This allows using CJK characters
	  if your font provides the requested glyphs.

	* COLORTERM is now set to "kmscon" to allow applications to detect
	  whether they run in kmscon.

	* /bin/login is now called with -p by default to reset the environment.
	  This prevents kmscon from passing weird environment variables to the
	  clients but still allows to start KMSCON with a customized
	  environment.
	  The new --reset-env variable controls this behavior (default: on).

	* Add kmsconvt@.service systemd template. This replaces the
	  kmscon@.service template and can now fully replace autovt@.service
	  which is provided by systemd-logind.

	* The DRM3D backend now uses gbm-surfaces and now longer depends on the
	  custom EGL extensions. Everything is now handled inside of mesa so we
	  are safe if the extensions are changed in the future.

	* Modularize kmscon. Most of the dependencies can now be loaded during
	  runtime and are no longer mandatory. This allows package-managers to
	  provide the kmscon binary as default package and all the backends in a
	  separate package to avoid huge dependencies.
	  Please note that this modularization still needs to be applied to
	  uterm so you shouldn't split the package yet, but instead wait for the
	  next release.

	* Freetype2 backend is now deprecated. Use the built-in 8x16 backend,
	  the unifont backend or the fully-featured pango backend.

	* bblit renderer is now built-in. You cannot deselect it, anymore.

	* libuterm reads boot_vga values now via udev. libpciaccess is no longer
	  needed and was removed entirely.

	* uterm video backends are now split into different modules. They still
	  need to be selected during compile-time, though. The next kmscon
	  release will finish this uterm split.
	  The dumb-video backend was renamed to drm2d. The drm-video backend was
	  renamed to drm3d.

	* libeloop now supports ONESHOT idle sources

	* Experimental cairo+pixman renderers. These should not be used in any
	  production systems! They are only provided for performance-testing and
	  to show how cairo/pixman modules can be included.

	* unifont font backend is now enabled by default. The build was heavily
	  improved to avoid long compilation times.

	* Symbol-versioning was added to all libraries. Library interfaces are
	  still not considered stable so don't package them separately! Feel
	  free to link them statically.

	* An experimental unfinished version of the UVT library has been added.
	  Use it only for testing purposes. The next kmscon release will include
	  documentation and more.
	  UVT implements virtual terminals in user-space. It will soon replace
	  the cdev-sessions in kmscon.

	* Lots of bug-fixes!

CHANGES WITH 6:
	* Allow arbitrary paths with --vt (kmscon)

	* xkbcommon is now mandatory. We need it to handle keyboard input
	  properly and since xkbcommon-0.2.0 is released, there is no reason to
	  not depend on it.
	  We also removed the plain-input backend with this change.

	* Snap window to console/font-size on resize (wlterm)

	* Adjust to new libwayland-1.0 (wlterm)

	* Many new command-line options for wlterm including --term, --login,
	  --palette, --sb-size and many --grab-* options.

	* fake-VTs no longer react on SIGUSR1/2. This was always broken and now
	  removed.

	* --switchvt works again and is now enabled by default.

	* --xkb-model was introduced. The other --xkb-<rmlvo> options also use
	  system-defaults instead of us-keymap as default value now.

	* wlterm works properly in maximized and fullscreen mode now

	* key-presses are now properly marked as "handled" so it is no longer
	  possible for two subsystems to handle the same key-press.

	* wlterm can now zoom the font size with ctrl+Plus/Minus

	* TSM now supports screen selections. wlterm is hooked up with this and
	  supports this, too. However, the VTE layer has not seen this yet so
	  everything is computed in the terminal for now. Next kmscon release
	  will include client-side mouse-protocol support.

	* Copy/Paste now works with wlterm

	* Key-repeat has been reworked and now allows adjusting repeat and delay
	  times.

	* Session support allows for multiple terminals (sessions) inside of
	  each seat. You can switch between the sessions, kill them and create
	  new terminals via keyboard shortcuts. Also several other sessions than
	  terminal sessions were introduced. However, all of them are
	  experimental and shouldn't be used.

	* TSM now supports alternate screen buffers. They're enabled by default.

	* Configuration handling has been reworked. Multiple config-files can
	  now be parsed and each seat has its own configuration file in
	  /etc/kmscon/<seat>.seat.conf.

	* The build-tools have been reworked. They should now work properly with
	  any option-combination imaginable.

	* --login option can now be used in config-files.

	* We print hints if keyboard-shortcut names are written with wrong
	  capitalization.

	* Improve systemd integration

	* CDev sessions emulate enough of the VT API to make X-Server run as
	  kmscon session. You can even run kmscon in default-mode as client in
	  another kmscon manager.

	* Bold fonts are now supported.

	* kmscon.1 manpage is available now.

	* ... and a lot of bugfixes

CHANGES WITH 5:
	* Idle sources are now faster registered and unregistered so they can
	  be used for any scheduling tasks

	* eloop got pre- and post-dispatch hooks to integrate external
	  event-loops better

	* Added pkg-config files for eloop, tsm and uterm

	* Added xkbcommon-keysyms.h as fallback

	* fakevt got removed. It is now integrated into kmscon core and is no
	  longer needed.

	* Cleaned up unicode, console and vte layer. It is now a fully
	  independent library calles TSM.

	* All helpers were prefixed with SHL_* and can be used in any project
	  inside of this repository. They are linked statically and mostly
	  inlined code.

	* VTE layer now handles ALT key

	* fbdev devices are automatically used if they are not run by DRM
	  drivers. Use --fbdev to force the use of fbdev devices only.

	* --vt=<num> now selects the TTY to use by kmscon on seat0

	* Added wlterm, a native terminal emulator for Wayland

	* Lots of bugfixes! Thanks to all the bug-reporters!

CHANGES WITH 4:
	* The "conf" subsystem was modularized so we can use it in other
	  binaries as well. It is also much easier to add new parameters now.

	* Remove internal dependencies. Several subsystems will be split into
	  separate libraries (like eloop, uterm, vte+console) so we should avoid
	  any internal dependencies between these. This shouldn't affect
	  performance, though.

	* New --seats argument which allows to specify what seats kmscon is
	  running on.

	* The old vt.[ch] subsystem is now merged into uterm_vt.c and a fake VT
	  backend was added. This allows to activate/deactivate kmscon via
	  keyboard shortcuts. This is for debugging only, though.

	* The VTE layer was extended a lot to support more advanced control
	  sequences and fix several bugs.

	* --dumb now forces kmscon to use non-accelerated rendering

	* The scrollback buffer now works. You can specify keyboard shortcuts
	  via --grab-* options. Default is: <Shift>Up/Down/Prior/Next

	* GL_EXT_unpack_subimage is not required anymore.

	* _Lots_ of speed improvements in the rendering path.

	* The unifont font backend was added. This is similar to 8x16 but has a
	  lot more characters.

	* ... and a lot of bugfixes

CHANGES WITH 3: (development release)
	* VTE support has been improved greatly. vt220 should be supported fully
	  except for multi-line characters.

	* glib dependency removed. Hashtables and unicode support is now
	  implemented in kmscon.

	* Configfiles are now supported. /etc/kmscon.conf and ~/.kmscon.conf are
	  read by kmscon on startup. They can include the same options as the
	  command line options of kmscon. However, command-line options have
	  precedence.

	* Multiple video objects are now supported per seat. That is, if you
	  have more than one graphics card per seat, all of them will be used by
	  kmscon. Multiple displays were supported from the beginning.

	* Modularized input backend. The XKB backend is fully optional and can
	  be activated/deactivated during runtime. The Dumb backend has been
	  renamed to "plain".

	* The eloop library is fully documented and should be API stable from
	  now on.

	* The font renderer subsystem has been rewritten and replaced with a new
	  subsystem which can load different font-renderers during runtime.
	  Several backends including static 8x16 backend has been added. It is
	  possible to compile kmscon without freetype2/pango dependencies now.

	* 2D blitting to framebuffers has been improved greatly. More devices
	  are supported now and blending is available, too. The 3D devices have
	  been updated to support these blitting operations via OpenGL. This may
	  be slow on older devices, though.

	* New text renderer subsystem has been added. It can load multiple
	  different text-renderers during runtime. The default renderer (bblit)
	  uses 2D blitting operations to render text. However, the gltex
	  renderer is also available (optionally) which renders with OpenGL
	  textures. This can improve performance greatly on modern devices.

	* Gcc optimizations are now enabled by default to improve rendering
	  performance.

CHANGES WITH 2: (development release)
	* Build scripts were improved and simplified. They also allow much more
	  control about the build process now. The source was split into several
	  different libraries.

	* Added llog.h helper for logging in libraries.

	* Eloop was moved into separate library and supports more more
	  use-cases now. It can be used as a standalone project.

	* Terminal emulator (vte.c) was improved a lot and can run vim now.

	* Console layer was rewritten and is now much faster and much more
	  standards compliant.

	* Uterm monitor was added. The monitor uses udev and systemd-logind to
	  watch the system for new seats and devices. This allows us to run on
	  multiple seats simultaneously and being hotplug-capable.

	* Uterm vt layer was added. This simply wraps the older VT layer so we
	  can switch to different VT systems on-the-fly.

	* New uterm video backends: The fbdev backend is now fully functional
	  kmscon can run on any fbdev device now. Furthermore, the dumb backend
	  was added which is simply an unaccelerated DRM backend that should
	  work even without EGL, GL, gbm, etc.

	* New 2D rendering API. In case OpenGL is not available, we now allow
	  blitting images into the framebuffer. This is used for fbdev and dumb
	  video devices.

	* Font renderer now depends on pango. This is is needed only until I get
	  the time to rewrite the freetype backend. But for now we depend on
	  pango so have full font support.

	* lots of small fixes

CHANGES WITH 1: (development release)
	* First kmscon release. For testing purposes only. Includes a rendering
	  pipeline and a very rudimentary terminal emulator.
