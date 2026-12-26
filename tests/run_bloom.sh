#!/bin/sh
# macOS: installed SDL2. Linux: SDL2 + GL development files; in CI use
# xvfb-run -a env LIBGL_ALWAYS_SOFTWARE=1 tests/run_bloom.sh
set -eu
cd "$(dirname "$0")/.."
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT HUP INT TERM
case "$(uname -s)" in
  Darwin) glm="-framework OpenGL" ;;
  Linux) glm="-lGL -lm" ;;
  *) echo 'This standalone pixel-test runner supports macOS and Linux.' >&2; exit 2 ;;
esac
# sdl2-config emits separate compiler and linker arguments.
# shellcheck disable=SC2046
"${CC:-cc}" -std=c11 -O2 -Iinclude -I"$(sdl2-config --prefix)/include" $(sdl2-config --cflags) \
  -DSDL_GL_SwapWindow=bloom_test_present -c src/eng_3d.c -o "$build/eng_3d.o"
# shellcheck disable=SC2046,SC2086
"${CC:-cc}" -std=c11 -O2 -Iinclude -I"$(sdl2-config --prefix)/include" $(sdl2-config --cflags) \
  tests/bloom_pixels.c "$build/eng_3d.o" $(sdl2-config --libs) $glm -o "$build/pixels"
"${build}/pixels" "${build}/odd-width.ppm"
