#!/bin/bash
#
# Cross compiles faf-uid.exe on Linux with MXE (https://mxe.cc).
#
# Usage: ./build_win32.sh [public key PEM file]
# Without a key file the example key from CMakeLists.txt is used.
#
# MXE needs the packages jsoncpp, cryptopp and icu4c for MXE_TARGET, see
# .github/workflows/release.yaml for how to install them prebuilt. Set MXE_DIR
# if your MXE is not in /usr/lib/mxe.

set -e

THIS_SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"

: ${MXE_DIR=/usr/lib/mxe}
: ${MXE_TARGET=x86_64-w64-mingw32.static}

cmake_args=()
if [ -n "$1" ]; then
  modulus="$(openssl rsa -noout -inform PEM -in "$1" -pubin -modulus)"
  cmake_args+=("-DUID_PUBKEY_BYTES=$(python3 "$THIS_SCRIPT_DIR/encode_openssl_modulus.py" "$modulus")")
fi

cd "$THIS_SCRIPT_DIR"

cmake \
  -DCMAKE_TOOLCHAIN_FILE="$MXE_DIR/usr/$MXE_TARGET/share/cmake/mxe-conf.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCRYPTOPP_LIBRARIES="$MXE_DIR/usr/$MXE_TARGET/lib/libcryptopp.a" \
  -DCRYPTOPP_INCLUDE_DIRS="$MXE_DIR/usr/$MXE_TARGET/include" \
  -DUID_SKIP_LEGACY=On \
  "${cmake_args[@]}" \
  -B build-win32
make -j8 -C build-win32
