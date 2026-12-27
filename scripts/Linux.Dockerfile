# Build toolchain only. Keep both the donor and the game out of this context.
FROM debian:bookworm-slim
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    cmake ninja-build build-essential ca-certificates pkg-config curl \
    libasound2-dev libpulse-dev libudev-dev libgl-dev libegl-dev libdrm-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev \
    libwayland-dev libxkbcommon-dev wayland-protocols libdecor-0-dev && \
    rm -rf /var/lib/apt/lists/*
COPY SDL2-2.32.10.tar.gz /tmp/
RUN cd /tmp && echo '5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165  SDL2-2.32.10.tar.gz' | sha256sum -c - && \
    tar xf SDL2-2.32.10.tar.gz && \
    cmake -S SDL2-2.32.10 -B obj -G Ninja -DCMAKE_BUILD_TYPE=Release \
          -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF -DSDL_TESTS=OFF \
          -DSDL_LIBC=ON -DSDL_RPATH=OFF -DSDL_JACK=OFF -DSDL_OSS=OFF && \
    cmake --build obj --parallel 4 && cmake --install obj && \
    rm -rf /tmp/obj /tmp/SDL2*
# Engine ABI uses fixed-width enum storage, supported by clang in C11 mode.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends clang && \
    rm -rf /var/lib/apt/lists/*
ENV CC=clang
