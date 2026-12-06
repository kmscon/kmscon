# KMSCON

![Build Status](https://github.com/kmscon/kmscon/actions/workflows/meson.yml/badge.svg?branch=main)

Kmscon is a simple terminal emulator based on linux kernel mode setting (KMS).
It is an attempt to replace the in-kernel VT implementation with a userspace
console. See kmscon(1) man-page for usage information.

## Requirements
### Mandatory dependencies
Kmscon requires the following software to run:
  - [libudev](https://www.freedesktop.org/software/systemd/man/libudev.html): providing input, video, etc. device hotplug support (>=v172)
  - [libxkbcommon](https://xkbcommon.org/): providing internationalized keyboard handling
  - **linux-headers**: linux kernel headers for ABI definitions

### Optional dependencies
#### Video

For video output at least one of the following is required:
- [libdrm](https://gitlab.freedesktop.org/mesa/drm): graphics access to DRM/KMS subsystemDRM: For unaccelerated drm output the "libdrm" library must be installed and accessible via pkg-config.
- **OpenGLES2**: For accelerated video output via OpenGLESv2 the following must be installed: libdrm, libgbm, egl, glesv2 (i.e., mesa)
- **fbdev**: For framebuffer video output the kernel headers must be installed and located in the default include path, and the kernel built with fbdev device support (which is disabled on some distributions).

#### Fonts
For font handling the following is required:
- **8x16**: static built-in font which does not require external dependencies.
- [psf](https://aeb.win.tue.nl/linux/kbd/font-formats-1.html): bitmap font backend, this requires no external dependencies, but you need to provide a path to a psf file that kmscon can read.
- [unifont](https://unifoundry.com/unifont/index.html): embed unifont in kmscon, this requires no external dependencies.
- [freetype](https://freetype.org/): lightweight font rendering, using only freetype2 and fontconfig.
- [pango](https://gitlab.gnome.org/GNOME/pango): drawing text with Pango requires: glib, pango, fontconfig, freetype2 and more

#### Seats
- [libseat](https://sr.ht/~kennylevinsen/seatd/): Kmscon can take a seat with libseat . In this case you must have either systemd-logind, elogind, or seatd configured. It allows to run kmscon as a regular user, and configure which GPU/input device are allowed for kmscon. The drawback is that kmscon-launch-gui won't work to launch another GUI that uses libseat, as the seat is already in use.
- If libseat is not present, kmscon will use its own VT handling, or a fake backend if VT is disabled in the kernel.

#### Terminfo
 - [ncurses](https://invisible-island.net/ncurses/) You need the `tic` executable from ncurses, to build kmscon.ti into a binary terminfo definition.

## Setup

On Debian-based system, to install the systemd service files in the right location, you need to install systemd-dev.
```bash
sudo apt install systemd-dev
```

On openSUSE, systemd.pc is shipped by the systemd package.

To build with manpages and documentation, the following is required:
 - xsltproc (packaged as `libxslt` in Fedora, `xsltproc` in Ubuntu/Debian, or `libxslt-tools` in openSUSE)
 - docbook stylesheets (packaged as `docbook-style-xsl` in Fedora, `docbook-xsl` in Ubuntu/Debian, or `docbook-xsl-stylesheets` in openSUSE)

## Download

Released tarballs can be found at: https://github.com/kmscon/kmscon/releases

## Install

### Compile dependencies
To build kmscon, you will need:
- meson
- gcc or clang toolchain
- cargo and a rust compiler for the Rust parts (kmscon-rs, including libtsm)

To compile the kmscon binary, run the standard meson commands:
```bash
meson setup build
````

By default this will install into `/usr/local`, you can change your prefix with `--prefix=/usr`
(or `meson configure build -Dprefix=/usr` after the initial meson setup).

Then build and install. Note that this requires ninja.
```bash
meson install -C build
```

The following meson options are available.
They can be used to select backends for several subsystems in kmscon.
If build-time dependencies cannot be satisfied, an option is automatically turned off, except if you
explicitly enable it via command line:

| option | default | description |
|:------|:-------:|:-----------|
|`extra_debug`| `false` | Additional debug outputs |
|`libseat`| `false` | Use libseat to get access to device (DRM and inputs) |
|`video_fbdev`| `auto` | Linux fbdev video backend |
|`video_drm2d`| `auto` | Linux DRM software-rendering backend |
|`video_drm3d`| `auto` | Linux DRM hardware-rendering backend |
|`font_psf`| `auto` | PC Screen font renderer, support psf1/psf2 |
|`font_unifont`| `auto` | Static built-in font, with integer scaling (Unicode Unifont) |
|`font_freetype`| `auto` | Freetype2 based scalable font renderer, also handle bitmap fonts |
|`font_pango`| `auto` | Pango based scalable font renderer |
|`renderer_gltex`| `auto` | OpenGLESv2 accelerated renderer |
|`docs`|`auto`| Build manpages and documentation |
|`term`|`kmscon`| Default $TERM value |


## Running

To get usage information, run:
```bash
kmscon --help
```
You can then run kmscon with:
```bash
kmscon [options]
```

### Locale

Kmscon queries and setups system locale settings before starting if built with dbus enabled.
Otherwise, you can set the keyboard layout in the `[keyboard]` table of `kmscon.toml`.
See `man kmscon.toml` for more information.

### Config file

The configuration file is `/etc/kmscon/kmscon.toml`, in the [TOML](https://toml.io) format. The command line only has
a few options, used by the systemd units, see `kmscon --help`. See `man kmscon.toml` for more information, or look at
[kmscon.toml.example](scripts/etc/kmscon.toml.example), which lists all the settings with their default values.

The old `kmscon.conf` format is no longer read.

## Differences from fbcon
### Loadkeys

loadkeys doesn't work in kmscon, as it doesn't use the kernel tty for input.
You can configure the layout in the `[keyboard]` table of kmscon.toml.
If you build kmscon with dbus support, you can also change the layout at runtime with `localectl set-keymap <keymap>`

### setfont

setfont doesn't work, as it sets the kernel font.
you can configure the font in kmscon.toml
```toml
[font]
engine = "freetype"
size = 18
# name is only for freetype/pango. Unifont and 8x16 use their own bitmap.
name = "Hack Nerd Font"
```

### GUI application

As kmscon is already using the GPU, starting a Desktop environment, or a graphic application won't work, as it won't be able to take the GPU.
There is a script, kmscon-launch-gui that put kmscon in the background, and is able to start a gui application.

`kmscon-launch-gui kmscube -c 100`

For some application like mpv, you need an additional wayland compositor, or the keyboard input won't work.

`kmscon-launch-gui cage -- mpv test.mp4`

## License

This software is licensed under the terms of an MIT-like license. Please see
[`COPYING`](./COPYING) for further information.

## History

This project was maintained in [Aetf's](https://github.com/Aetf/kmscon) fork for 11 years, before coming back here in 2025
