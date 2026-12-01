#!/usr/bin/env bash
set -euo pipefail
mkdir -p deps
fetch(){
 local repo=$1 rev=$2 dest=$3
 mkdir -p "$dest"
 git -C "$dest" init -q
 git -C "$dest" fetch --depth 1 "https://github.com/$repo.git" "$rev"
 git -C "$dest" checkout -q --detach FETCH_HEAD
 test "$(git -C "$dest" rev-parse HEAD)" = "$rev"
 git -C "$dest" submodule update --init --recursive --depth 1
}
fetch paullouisageneau/libdatachannel 443f6934d9007eb7076ab7825ba330f355fcbead deps/libdatachannel
fetch Mbed-TLS/mbedtls 068ff080b369adfac81509f9b57b2afabaf82dc5 deps/mbedtls

fetch lieff/minih264 fb3fa2faf21d588b39ab68999a919940abe301a5 deps/minih264
