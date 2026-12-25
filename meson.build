project('vlc-facedetection', 'cpp',
        version: '1.0.0',
        default_options: ['cpp_std=c++17', 'warning_level=3', 'buildtype=release']
)

cc  = meson.get_compiler('cpp')
inc = include_directories('.')

# `required: false` would still use OpenMP when found, so the lookup only happens when it is wanted.
if get_option('openmp')
    openmp_dep = dependency('openmp')
else
    openmp_dep = dependency('', required: false)
endif

cpp_args = []
if get_option('extra_warnings')
    cpp_args += ['-Wall', '-Wextra', '-Wpedantic']
endif

# facedetectcnn.h rejects more than one SIMD level, so only one is chosen: AVX512, then NEON, then AVX2.
simd = 'none'
if get_option('enable_avx512')
    simd = 'avx512'
    cpp_args += ['-D_ENABLE_AVX512', '-mavx512f', '-mavx512bw', '-mavx512dq', '-mavx512vl']
elif get_option('enable_neon')
    simd = 'neon'
    cpp_args += ['-D_ENABLE_NEON']
elif get_option('enable_avx2') and host_machine.cpu_family() in ['x86', 'x86_64']
    simd = 'avx2'
    cpp_args += ['-D_ENABLE_AVX2', '-mavx2', '-mfma']
endif
if host_machine.system() == 'darwin'
    cpp_args += ['-fvisibility=hidden']
endif

common_deps = []
if openmp_dep.found()
    common_deps += openmp_dep
endif

face_srcs = [
    'facedetectcnn.cpp',
    'facedetectcnn-model.cpp',
    'facedetectcnn-data.cpp',
]

face_lib = static_library(
    'facedetection',
    face_srcs,
    include_directories: inc,
    cpp_args: cpp_args,
    dependencies: common_deps,
    pic: true,
    install: false
)

# Tests need no VLC and are never installed. They link the static library, so the model symbols are all there.
test_facedetection = executable(
    'test_facedetection',
    'tests/test_facedetection.cpp',
    include_directories: inc,
    cpp_args: cpp_args,
    dependencies: common_deps,
    link_with: face_lib,
    build_by_default: false,
    install: false
)
test_init_race = executable(
    'test_init_race',
    'tests/test_init_race.cpp',
    include_directories: inc,
    cpp_args: cpp_args,
    dependencies: common_deps + [dependency('threads')],
    link_with: face_lib,
    build_by_default: false,
    install: false
)
# an oversized allocation has to fail with bad_alloc, not abort the sanitizer's allocator
sanitizer_env = environment()
sanitizer_env.prepend('ASAN_OPTIONS', 'halt_on_error=1:abort_on_error=1:allocator_may_return_null=1', separator: ':')
sanitizer_env.prepend('TSAN_OPTIONS', 'allocator_may_return_null=1', separator: ':')
test('facedetection', test_facedetection, env: sanitizer_env)
test('init_race', test_init_race)
test('build_config', find_program('python3'), args: ['-I', files('tests/test_build_config.py'), meson.project_source_root()], timeout: 600)

build_plugin = get_option('build_vlc_plugin')

if build_plugin
    vlc_deps = []
    vlc_plugin_dep = dependency('vlc-plugin', required: false, method: 'pkg-config')
    if vlc_plugin_dep.found()
        vlc_deps += vlc_plugin_dep
    else
        vlccore_dep = dependency('vlccore', required: true, method: 'pkg-config')
        vlc_deps += vlccore_dep
    endif

    plugin_root = get_option('vlc_plugins_dir')
    if plugin_root == ''
        plugin_root = meson.project_build_root() / 'vlc-plugins'
    endif
    plugin_install_dir = plugin_root / 'video_filter'

    # VLC's own tree supplies these through its build system and config.h; a standalone build has to set them.
    # restrict: VLC 4's public headers use C99 `restrict`, which C++ spells __restrict.
    plugin_cpp_args = cpp_args + [
        '-DMODULE_STRING="facedetection"',
        '-DN_(str)=str',
        '-Drestrict=__restrict',
        # a loadable (not built-in) module: defines vlc_module_name and the plain vlc_entry symbols
        '-DVLC_DYNAMIC_PLUGIN',
    ]

    # VLC only loads plugins named lib<name>_plugin.so, so the target is facedetection_plugin
    # with the platform's normal shared-library suffix.
    shared_module(
        'facedetection_plugin',
        ['facedetection.cpp'],
        cpp_args: plugin_cpp_args,
        include_directories: inc,
        link_with: face_lib,
        dependencies: vlc_deps + common_deps,
        install: true,
        install_dir: plugin_install_dir
    )
else
    message('VLC plugin skipped: -Dbuild_vlc_plugin=true to enable.')
endif

summary({
            'OpenMP': openmp_dep.found(),
            'Build VLC plugin': build_plugin,
        }, section: 'Build configuration', bool_yn: true)
summary({'SIMD': simd}, section: 'Build configuration')
