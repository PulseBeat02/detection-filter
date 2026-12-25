[![Build](https://github.com/PulseBeat02/detection-filter/actions/workflows/build.yml/badge.svg)](https://github.com/PulseBeat02/detection-filter/actions)

# Face Detection VLC Filter

This project uses C++ to build a face detection video filter plugin for **VLC 4.X** API. It builds two files, 
`libfacedetection.a` (static library) and `libfacedetection_plugin.so` (VLC video filter plugin). We use the
libfacedetection library by Shiqi Yu and the OpenCV library for image processing.

This project was sponsored by [VideoLAN](https://www.videolan.org/). Thank you to Jean-Baptiste Kempf and the VideoLAN
team for their guidance.

## Prerequisites

You need to have VLC 4.X headers installed, along with Meson and a C++ compiler. Make sure you have all VLC dependencies 
for building plugins installed as well.

## Quick start (Meson)

From the project root:

```bash
meson setup build -Dbuild_vlc_plugin=true -Dopenmp=true -Denable_avx2=true
meson compile -C build
meson install -C build
```

This will produce:
```
build/libfacedetection.a
build/vlc-plugins/video_filter/libfacedetection_plugin.so
```

Builds default to `buildtype=release`; pass `-Dbuildtype=debug` for a debug build. `-Dopenmp=false` really builds
without OpenMP. Only one SIMD level is used: `-Denable_avx512=true` wins over `-Denable_neon=true`, which wins over
`-Denable_avx2=true` (the default, which applies on x86 only).

The tests need no VLC, but the build directory above is configured for the plugin and needs the VLC 4 development
files. To run the tests without them, configure a separate build directory:

```bash
meson setup build-tests -Dbuild_vlc_plugin=false
meson test -C build-tests
```

## Licensing

This project is licensed under the GPLv3 license. See the [LICENSE](https://code.videolan.org/videolan/vlc#license) file for details. We follow the same rules
as VLC for licensing.