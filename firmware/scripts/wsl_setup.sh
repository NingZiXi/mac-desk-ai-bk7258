#!/usr/bin/env bash
# One-time setup of the BK7258 build environment in WSL Ubuntu (tested on 24.04, as root).
# Installs build tools, ARM GCC 10.3-2021.10 (the version the Armino SDK expects under /opt),
# fetches the Armino SMP SDK and Beken's official xiaozhi solution at the same release tag,
# and creates a Python venv with the build scripts' dependencies.
set -e

TAG=${TAG:-release/v3.1.1.9}          # SDK and xiaozhi solution must use the same tag
ARMINO=${ARMINO:-$HOME/armino}
GCC=/opt/gcc-arm-none-eabi-10.3-2021.10

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq make cmake ninja-build python3-pip python3-venv git bzip2 curl xz-utils

if [ ! -x "$GCC/bin/arm-none-eabi-gcc" ]; then
    curl -sSL -o /tmp/gcc.tar.bz2 \
        "https://developer.arm.com/-/media/Files/downloads/gnu-rm/10.3-2021.10/gcc-arm-none-eabi-10.3-2021.10-x86_64-linux.tar.bz2"
    tar -xjf /tmp/gcc.tar.bz2 -C /opt
    rm /tmp/gcc.tar.bz2
fi

mkdir -p "$ARMINO" && cd "$ARMINO"
[ -d bk_avdk_smp ]    || git clone --depth 1 --branch "$TAG" https://github.com/bekencorp/bk_avdk_smp.git
[ -d smp_ai_xiaozhi ] || git clone --branch "$TAG" https://gitee.com/bekencorp/smp_ai_xiaozhi.git

# Python 3.12 has no distutils (setuptools brings it back); click 8.2 drops MultiCommand
[ -d venv ] || python3 -m venv venv
. venv/bin/activate
pip install -q pycryptodome click_option_group future cryptography jinja2 PyYAML cbor2 intelhex setuptools "click<8.2"

"$GCC/bin/arm-none-eabi-gcc" --version | head -1
echo "Done. Build with: bash build.sh"
