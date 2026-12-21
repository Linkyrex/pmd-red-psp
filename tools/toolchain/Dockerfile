# The build's tools: PSPDEV (pinned), the ARM assembler for pret's data and
# songs (pinned: tools/romdata.list.xz fits objects built exactly like this),
# and what pret's own tools need.
FROM ubuntu:24.04
ARG PSPDEV_RELEASE=v20261203
ARG XPACK=14.2.1-1.1
RUN apt-get update && apt-get install -y --no-install-recommends build-essential git ca-certificates curl xz-utils perl \
    python3 python3-numpy libpng-dev pkg-config libusb-0.1-4 libreadline8t64 libgpgme11t64 libarchive13t64 libmpc3 libmpfr6 \
 && rm -rf /var/lib/apt/lists/*
RUN case "$(uname -m)" in aarch64) A=ubuntu-24.04-arm-arm64; X=arm64;; *) A=ubuntu-latest-x86_64; X=x64;; esac \
 && curl -fsSL "https://github.com/pspdev/pspdev/releases/download/${PSPDEV_RELEASE}/pspdev-$A.tar.gz" | tar xz -C /opt \
 && mkdir -p /opt/xpack \
 && curl -fsSL "https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download/v${XPACK}/xpack-arm-none-eabi-gcc-${XPACK}-linux-$X.tar.gz" \
    | tar xz -C /opt/xpack --strip-components=1
ENV PSPDEV=/opt/pspdev PATH=/opt/pspdev/bin:/opt/xpack/bin:$PATH
