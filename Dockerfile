# RISC-V-TLM image, built from the source tree it is built in (not from a clone of master)
FROM ubuntu:24.04
LABEL maintainer="Màrius Montón"
ENV SYSTEMC_VERSION=3.0.2
ENV SYSTEMC_HOME=/opt/systemc

RUN apt-get update -q && apt-get install -qy --no-install-recommends \
      build-essential ca-certificates cmake curl ninja-build \
      libboost-dev libspdlog-dev \
      gcc-riscv64-unknown-elf binutils-riscv64-unknown-elf \
      xterm \
    && apt-get clean && rm -rf /var/lib/apt/lists/*

RUN mkdir -p /tmp/systemc \
    && curl -sSL https://github.com/accellera-official/systemc/archive/refs/tags/$SYSTEMC_VERSION.tar.gz \
       | tar xz -C /tmp/systemc --strip-components=1 \
    && cmake -S /tmp/systemc -B /tmp/systemc/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
       -DCMAKE_CXX_STANDARD=17 -DCMAKE_INSTALL_PREFIX=$SYSTEMC_HOME \
    && cmake --build /tmp/systemc/build && cmake --install /tmp/systemc/build \
    && rm -rf /tmp/systemc

WORKDIR /usr/src/RISC-V-TLM
COPY . .
RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build \
    && ln -s /usr/src/RISC-V-TLM/build/RISCV_TLM /usr/local/bin/RISCV_TLM

WORKDIR /usr/src/RISC-V-TLM/tests
