# SPDX-FileCopyrightText: 2022 Aetf <aetf@unlimited-code.works>
#
# SPDX-License-Identifier: MIT

#
# Rust
# kmscon-rs is the single static library holding all the Rust code: libtsm
# and its C bindings, and the modules converted from C. The kmscon binary
# links it and exports its symbols (export_dynamic) so that plugins can use
# them. The rlib is for the Rust integration tests and doctests.
#

src_inc = [include_directories('.')]

subdir('shl')

subdir('tsm')

kmscon_rs_pkg = rust.workspace().package()
# panic=abort, like the Cargo release profile: a panic can't unwind through
# the C callers anyway, and the unwinding code is not needed.
kmscon_rs = kmscon_rs_pkg.library(
    'kmscon_rs',
    rust_abi: 'c',
    rust_args: ['-C', 'panic=abort'],
)
kmscon_rs_rlib = kmscon_rs_pkg.library('kmscon_rs+10', rust_abi: 'rust')
# The Rust code needs shl, which needs the
# logger in kmscon_rs: link them together, so any executable can use
# kmscon_rs alone.
kmscon_rs_deps = declare_dependency(
    include_directories: tsm_inc,
    link_with: kmscon_rs,
    dependencies: [shl_deps],
)

# The test harness needs unwinding to report failing tests.
rust.test('kmscon_rs', kmscon_rs, rust_args: ['-C', 'panic=unwind'])

#
# Binary File Compiler
#
embed_gen = generator(
    python,
    arguments: [
        meson.project_source_root() / 'tools' / 'embedded_file.py',
        '@EXTRA_ARGS@',
        '@INPUT@',
        '@BUILD_DIR@',
    ],
    output: ['@PLAINNAME@.bin.h', '@PLAINNAME@.bin.c'],
)
shader_regex = [
    '--regex',
    '^/\\*.*$',
    '',  # Start of multi-line comment
    '--regex',
    '^ \\*.*$',
    '',  # Multi-line comment body
    '--regex',
    '^[ \\t]*',
    '',  # Indentation whitespace
    '--regex',
    '[\\r\\n]',
    '',  # Newlines
]


subdir('font')
subdir('input')
subdir('video')
subdir('render')
subdir('misc')
subdir('uterm')

#
# Binaries
# These are the sources for the main binaries and test programs. They mostly
# consists of a single source file only and include all the libraries that are
# built as part of kmscon.
#

kmscon_srcs = [
    'seat.c',
    'locker.c',
    'main.c',
    'terminal.c',
]
kmscon_dep = [
    xkbcommon_deps,
    kmscon_rs_deps,
    threads_deps,
    dl_deps,
    shl_deps,
    eloop_deps,
    uterm_deps,
    render_deps,
    font_deps,
    misc_deps,
]
if enable_pam
    kmscon_dep += pam_deps
endif

# kmscon exports its symbols for the plugins, but the version script hides
# the Rust internal symbols of kmscon_rs, so the linker can drop the unused
# ones.
kmscon_sym = files('kmscon.sym')
kmscon = executable(
    'kmscon',
    kmscon_srcs,
    dependencies: kmscon_dep,
    export_dynamic: true,
    link_args: ['-Wl,--version-script=' + (
        meson.current_source_dir() / 'kmscon.sym'
    )],
    link_depends: kmscon_sym,
    install: true,
    install_dir: bindir,
)
