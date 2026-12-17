#!/bin/bash
#
# Usage: ./build_linux.sh [public key PEM file]
# Without a key file the example key from CMakeLists.txt is used.

set -e

THIS_SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"

# keep in sync with .github/workflows/release.yaml
JSONCPP_VERSION=1.7.7
CRYPTOPP_VERSION=8_9_0

cmake_args=()
if [ -n "$1" ]; then
  modulus="$(openssl rsa -noout -inform PEM -in "$1" -pubin -modulus)"
  cmake_args+=("-DUID_PUBKEY_BYTES=$(python3 "$THIS_SCRIPT_DIR/encode_openssl_modulus.py" "$modulus")")
fi

cd "$THIS_SCRIPT_DIR"

[ -d jsoncpp-build ] || {
wget https://github.com/open-source-parsers/jsoncpp/archive/$JSONCPP_VERSION.tar.gz -O jsoncpp.tar.gz
tar xfz jsoncpp.tar.gz
cmake \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DJSONCPP_WITH_POST_BUILD_UNITTEST=OFF \
  -DBUILD_STATIC_LIBS=ON \
  -DBUILD_SHARED_LIBS=OFF \
  -B jsoncpp-build \
  -S jsoncpp-$JSONCPP_VERSION
make -j8 -C jsoncpp-build
}

[ -d cryptopp ] || {
wget https://github.com/weidai11/cryptopp/archive/CRYPTOPP_$CRYPTOPP_VERSION.zip -O cryptopp.zip
unzip -q ./cryptopp.zip
mv cryptopp-CRYPTOPP_$CRYPTOPP_VERSION cryptopp
make -j8 -C cryptopp -f GNUmakefile CXXFLAGS='-DNDEBUG -O3' libcryptopp.a
}

cmake \
  -DJSONCPP_LIBRARIES="$THIS_SCRIPT_DIR/jsoncpp-build/src/lib_json/libjsoncpp.a" \
  -DJSONCPP_INCLUDE_DIRS="$THIS_SCRIPT_DIR/jsoncpp-$JSONCPP_VERSION/include" \
  -DCRYPTOPP_LIBRARIES="$THIS_SCRIPT_DIR/cryptopp/libcryptopp.a" \
  -DCRYPTOPP_INCLUDE_DIRS="$THIS_SCRIPT_DIR" \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  "${cmake_args[@]}" \
  -B build
make -j8 -C build
