#!/usr/bin/env bash
# Native system SDL build, or a portable x86_64 build with SDL linked in.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p dist build
if [[ ! -f upstream/earthbound/src/vendor/tamp/tamp/_c_src/tamp/common.c ]]; then
    python3 scripts/sources.py
fi
case "${1:-}" in
    "")
        cmake -G Ninja -S . -B build/linux -DCMAKE_BUILD_TYPE=Release
        cmake --build build/linux --parallel "${JOBS:-4}"
        install -m 755 build/linux/EarthBound dist/EarthBound ;;
    --portable)
        [[ "$(uname -m)" == x86_64 ]] || exit 2
        mkdir -p build/download build/portable
        sdl=SDL2-2.32.10.tar.gz
        if [[ ! -f build/download/$sdl ]]; then
            curl --retry 3 -fsSL "https://www.libsdl.org/release/$sdl" -o "build/download/$sdl.tmp"
            mv "build/download/$sdl.tmp" "build/download/$sdl"
        fi
        echo "5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165  build/download/$sdl" | sha256sum -c -
        if [[ ! -f build/linux-toolchain-id || scripts/Linux.Dockerfile -nt build/linux-toolchain-id ]] ||
            ! docker image inspect "$(cat build/linux-toolchain-id)" &>/dev/null; then
            docker build --iidfile build/linux-toolchain-id -f scripts/Linux.Dockerfile build/download
        fi
        # Mount only source inputs, never the donor image, keystore or save directory.
        mounts=()
        for item in CMakeLists.txt native third_party tests upstream/earthbound/src; do
            mounts+=(-v "$PWD/$item:/src/$item:ro")
        done
        docker run --rm --network none -u "$(id -u):$(id -g)" "${mounts[@]}" \
            -v "$PWD/build/portable:/out" -w /src -e JOBS="${JOBS:-4}" \
            "$(cat build/linux-toolchain-id)" sh -ec '
                cmake -S . -B /out -G Ninja -DCMAKE_C_COMPILER=clang -DEB_STATIC_SDL=ON -DCMAKE_BUILD_TYPE=Release
                cmake --build /out --parallel "$JOBS"
                strip --strip-all -o /out/EarthBound.stripped /out/EarthBound
            '
        install -m 755 build/portable/EarthBound.stripped dist/EarthBound ;;
    *) echo 'Usage: scripts/linux.sh [--portable]' >&2; exit 2 ;;
esac
dist/EarthBound --help
sha256sum dist/EarthBound
