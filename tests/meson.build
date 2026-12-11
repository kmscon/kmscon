# SPDX-FileCopyrightText: 2022 Aetf <aetf@unlimited-code.works>
#
# SPDX-License-Identifier: MIT

# The tests check their results with assert(), keep it even when
# b_ndebug disables it for release builds.
test_c_args = ['-UNDEBUG']

test_key = executable('test_key', 'test_key.c', c_args: test_c_args)

test_shl = executable(
    'test_shl',
    'test_shl.c',
    c_args: test_c_args,
    dependencies: [kmscon_rs_deps, shl_deps, check_deps],
)
test(
    'test_shl',
    test_shl,
    protocol: 'tap',
    env: {'CK_TAP_LOG_FILE_NAME': '-', 'CK_VERBOSITY': 'silent'},
)

test_text = executable(
    'test_text',
    'test_text.c',
    c_args: test_c_args,
    dependencies: [kmscon_rs_deps, shl_deps],
)
test('test_text', test_text)

test_bbulk = executable(
    'test_bbulk',
    'test_bbulk.c',
    c_args: test_c_args,
    include_directories: src_inc,
    dependencies: [kmscon_rs_deps, htable_deps],
)
test('test_bbulk', test_bbulk)

test_asciinema = executable(
    'test_asciinema',
    'test_asciinema.c',
    '../src/misc/asciinema.c',
    c_args: test_c_args,
    include_directories: misc_inc,
    dependencies: [kmscon_rs_deps, shl_deps, eloop_deps],
)
test('test_asciinema', test_asciinema)

if enable_font_freetype
    test_font_freetype = executable(
        'test_font_freetype',
        'test_font_freetype.c',
        c_args: test_c_args,
        include_directories: src_inc,
        dependencies: [
            kmscon_rs_deps,
            freetype_deps,
            fontconfig_deps,
            threads_deps,
            shl_deps,
        ],
    )
    test('test_font_freetype', test_font_freetype)
endif

test_conf = executable(
    'test_conf',
    'test_conf.c',
    c_args: test_c_args,
    include_directories: [src_inc, misc_inc],
    dependencies: [kmscon_rs_deps, shl_deps],
)
test('test_conf', test_conf)


test_tsm = executable(
    'test_tsm',
    'test_tsm.c',
    c_args: test_c_args,
    dependencies: [kmscon_rs_deps],
)
test('test_tsm', test_tsm)

subdir('tsm')
