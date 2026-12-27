#!/bin/bash
# fetch.sh FOLDER : downloads what the build needs (1.4 GB) into FOLDER and makes the build container. For GitHub; works on any Linux with Docker.
set -e; H=$(cd "$(dirname "$0")" && pwd); mkdir -p "$1"; cd "$1"
get() { awk -v n="$1" -v c="$2" '$1==n{print $c}' "$H/sources.txt"; }
repo() { [ -d "$2/.git" ] || { git init -q "$2"; git -C "$2" remote add origin "$(get $1 2)"; }; git -C "$2" fetch -q --depth 1 origin "$(get $1 3)"; git -C "$2" checkout -q -f FETCH_HEAD; git -C "$2" submodule -q update --init --depth 1; }
repo RETROARCH RetroArch; repo PCSX pcsx_rearmed
docker build -q -t sf3000-build "$H/../docker"
if [ ! -x sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin/mips-mti-linux-gnu-gcc ]; then
  curl -fsSL --retry 3 -o sdk.tar.gz "$(get TOOLCHAIN 2)"; echo "$(get TOOLCHAIN 3)  sdk.tar.gz" | sha256sum -c
  mkdir -p sdk; tar -C sdk -xzf sdk.tar.gz; rm sdk.tar.gz
  docker run --rm --network none -v "$PWD/sdk:/opt/sdk" sf3000-build sh -c 'cd /opt/sdk/*/ && ./relocate-sdk.sh'
fi
