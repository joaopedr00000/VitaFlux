#!/usr/bin/env bash
set -euo pipefail
# Upstream VitaSDK PR #298 fixes BASE_PREL/GOT relocation handling.
# Pin source rather than ignoring unsupported relocations.
if command -v apt-get >/dev/null; then
  # Require complete package indexes; avoid a long HTTP timeout or stale lists.
  for src in /etc/apt/sources.list /etc/apt/sources.list.d/*.sources /etc/apt/sources.list.d/*.list; do
    [ -f "$src" ] || continue
    sed -i "s|http://archive.ubuntu.com/ubuntu|https://archive.ubuntu.com/ubuntu|g; s|http://security.ubuntu.com/ubuntu|https://security.ubuntu.com/ubuntu|g" "$src"
  done
  if ! apt-get -o Acquire::Retries=1 -o Acquire::https::Timeout=20 -o APT::Update::Error-Mode=any update -qq; then
    echo "Primary Ubuntu mirrors unavailable; trying Azure mirror"
    for src in /etc/apt/sources.list /etc/apt/sources.list.d/*.sources /etc/apt/sources.list.d/*.list; do
      [ -f "$src" ] || continue
      sed -i "s|https://archive.ubuntu.com/ubuntu|https://azure.archive.ubuntu.com/ubuntu|g; s|https://security.ubuntu.com/ubuntu|https://azure.archive.ubuntu.com/ubuntu|g" "$src"
    done
    apt-get -o Acquire::Retries=2 -o Acquire::https::Timeout=20 -o APT::Update::Error-Mode=any update -qq
  fi
  apt-get -o Acquire::Retries=2 -o Acquire::https::Timeout=20 install -y -qq build-essential autoconf automake curl pkg-config libzip-dev zlib1g-dev libyaml-dev
elif command -v apk >/dev/null; then
  apk add --no-cache build-base autoconf automake curl pkgconf libzip-dev zlib-dev yaml-dev
fi
if [ ! -f "$VITASDK/arm-vita-eabi/lib/libvpx.a" ]; then
  if command -v vdpm >/dev/null; then vdpm install libvpx
  elif command -v pacman >/dev/null; then pacman -S --noconfirm --needed libvpx
  else echo "VitaSDK libvpx package required"; exit 1; fi
fi
test -f "$VITASDK/arm-vita-eabi/include/vpx/vpx_decoder.h"
if [ ! -f "$VITASDK/arm-vita-eabi/include/taihen.h" ] || [ ! -f "$VITASDK/arm-vita-eabi/lib/libtaihen_stub.a" ]; then
  if command -v vdpm >/dev/null; then vdpm install taihen
  elif command -v pacman >/dev/null; then pacman -S --noconfirm --needed taihen
  else echo "VitaSDK taihen package required"; exit 1; fi
fi
test -f "$VITASDK/arm-vita-eabi/include/taihen.h"
test -f "$VITASDK/arm-vita-eabi/lib/libtaihen_stub.a"
# Fail before the long dependency build if the pinned SDK lacks the voice
# adoption import. Older headers omit its prototype, not its NID.
arm-vita-eabi-nm -g --defined-only "$VITASDK/arm-vita-eabi/lib/libSceAudio_stub.a" > /tmp/vf-audio-stub-symbols.txt
if ! grep -E '[[:space:]]sceAudioOutSetAdopt_forUser
# Fixed-point SpeexDSP 1.2.1; checksum pinned to the VitaSDK package source.
speex_archive=/tmp/vf-speexdsp.tar.gz
speex_sha=8c777343e4a6399569c72abc38a95b24db56882c83dbdb6c6424a5f4aeb54d3d
speex_ok=0
for url in \
  https://downloads.xiph.org/releases/speex/speexdsp-1.2.1.tar.gz \
  https://ftp.osuosl.org/pub/xiph/releases/speex/speexdsp-1.2.1.tar.gz \
  https://deb.debian.org/debian/pool/main/s/speexdsp/speexdsp_1.2.1.orig.tar.gz; do
  rm -f "$speex_archive"
  if curl -fL --retry 2 --retry-all-errors --connect-timeout 15 --max-time 90 "$url" -o "$speex_archive" && printf '%s  %s\n' "$speex_sha" "$speex_archive" | sha256sum -c -; then
    speex_ok=1
    break
  fi
  echo "SpeexDSP source unavailable or checksum mismatch: $url" >&2
done
if [ "$speex_ok" != 1 ]; then
  rm -f "$speex_archive"
  echo "Unable to retrieve pinned SpeexDSP 1.2.1 archive" >&2
  exit 1
fi
tar -xf /tmp/vf-speexdsp.tar.gz -C /tmp
(cd /tmp/speexdsp-1.2.1 && CC=arm-vita-eabi-gcc AR=arm-vita-eabi-ar RANLIB=arm-vita-eabi-ranlib CFLAGS="-O2" ./configure --host=arm-vita-eabi --prefix="$VITASDK/arm-vita-eabi" --enable-fixed-point --disable-shared --enable-static && make -j2 && make install)
test -f "$VITASDK/arm-vita-eabi/lib/libspeexdsp.a"
# Report internal library SIMD symbols independently from our explicit NEON conversion.
arm-vita-eabi-nm "$VITASDK/arm-vita-eabi/lib/libvpx.a" > /tmp/vf-libvpx-symbols.txt
printf "libvpx defined NEON symbols: "
grep -Ec '[[:space:]][Tt][[:space:]].*_neon([[:space:]]|$)' /tmp/vf-libvpx-symbols.txt || true
git init -q /tmp/vita-toolchain
git -C /tmp/vita-toolchain fetch --depth 1 https://github.com/vitasdk/vita-toolchain.git fccf894c28651221d79de87b213f4cdc8f1e9104
git -C /tmp/vita-toolchain checkout --detach FETCH_HEAD
git -C /tmp/vita-toolchain submodule update --init --recursive --depth 1
curl -fL --retry 3 https://github.com/vitasdk/artifacts/releases/download/libelf-0.8.13/libelf-0.8.13.tar.gz -o /tmp/libelf.tar.gz
echo "591a9b4ec81c1f2042a97aa60564e0cb79d041c52faa7416acb38bc95bd2c76d  /tmp/libelf.tar.gz" | sha256sum -c -
tar -xf /tmp/libelf.tar.gz -C /tmp
(
  cd /tmp/libelf-0.8.13
  sed -i "s/AC_CHECK_SIZEOF(long long,0)/AC_CHECK_SIZEOF(long long,8)/" configure.in
  autoreconf -i
  CC=cc ./configure --prefix=/tmp/vita-deps --disable-shared --enable-static
  make -j2
  make install
)
export PKG_CONFIG_PATH=/tmp/vita-deps/lib/pkgconfig
CC=cc CXX=c++ cmake -S /tmp/vita-toolchain -B /tmp/vita-toolchain/build -DCMAKE_BUILD_TYPE=Release -DTOOLCHAIN_DEPS_DIR=/tmp/vita-deps -Dlibelf_LIBRARY=/tmp/vita-deps/lib/libelf.a -DUSE_BUNDLED_ENDIAN_H=ON
cmake --build /tmp/vita-toolchain/build --target vita-elf-create -j2
converter=/tmp/vita-toolchain/build/src/vita-elf-create
test -x "$converter"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVITA_ELF_CREATE="$converter"
 # Continue independent targets after an error to collect all portability failures in one run.
cmake --build build --target vitaflux -j4 -- -k
# Check the active main object calls the actual context handler.
main_obj="$(find build/CMakeFiles/vitaflux.dir/src -maxdepth 1 -type f \( -name main.c.obj -o -name main.c.o \) -print -quit)"
test -n "$main_obj" || { echo "Active VitaFlux main object missing"; exit 1; }
arm-vita-eabi-nm -u "$main_obj" > build/touch-main-symbols.txt
grep -E '[[:space:]]U[[:space:]]+browser_long_press$' build/touch-main-symbols.txt || { echo "Active main does not reference browser_long_press"; exit 1; }
arm-vita-eabi-nm build/vitaflux > build/rtc-symbols.txt
grep -E '[[:space:]][Tt][[:space:]]+browser_long_press$' build/rtc-symbols.txt || { echo "Linked long press handler missing"; exit 1; }
echo "Touch integration verified: active main calls linked browser_long_press."
# GCC weak gthread references do not extract archive members themselves.
for symbol in pthread_cancel pthread_once pthread_mutex_lock pthread_cond_wait pthread_cond_timedwait pthread_join pthread_key_create pthread_setspecific; do
  if ! grep -Eq "[[:space:]][TtWw][[:space:]]$symbol$" build/rtc-symbols.txt; then
    echo "RTC required pthread definition missing: $symbol"
    exit 1
  fi
done
arm-vita-eabi-readelf -r build/vitaflux > build/relocations.txt
cmake --build build -j2
 /tmp/vf-audio-stub-symbols.txt; then
  echo "Missing SceAudio voice adoption import (NID 0x26C82AF2)"
  exit 1
fi
# Fixed-point SpeexDSP 1.2.1; checksum pinned to the VitaSDK package source.
speex_archive=/tmp/vf-speexdsp.tar.gz
speex_sha=8c777343e4a6399569c72abc38a95b24db56882c83dbdb6c6424a5f4aeb54d3d
speex_ok=0
for url in \
  https://downloads.xiph.org/releases/speex/speexdsp-1.2.1.tar.gz \
  https://ftp.osuosl.org/pub/xiph/releases/speex/speexdsp-1.2.1.tar.gz \
  https://deb.debian.org/debian/pool/main/s/speexdsp/speexdsp_1.2.1.orig.tar.gz; do
  rm -f "$speex_archive"
  if curl -fL --retry 2 --retry-all-errors --connect-timeout 15 --max-time 90 "$url" -o "$speex_archive" && printf '%s  %s\n' "$speex_sha" "$speex_archive" | sha256sum -c -; then
    speex_ok=1
    break
  fi
  echo "SpeexDSP source unavailable or checksum mismatch: $url" >&2
done
if [ "$speex_ok" != 1 ]; then
  rm -f "$speex_archive"
  echo "Unable to retrieve pinned SpeexDSP 1.2.1 archive" >&2
  exit 1
fi
tar -xf /tmp/vf-speexdsp.tar.gz -C /tmp
(cd /tmp/speexdsp-1.2.1 && CC=arm-vita-eabi-gcc AR=arm-vita-eabi-ar RANLIB=arm-vita-eabi-ranlib CFLAGS="-O2" ./configure --host=arm-vita-eabi --prefix="$VITASDK/arm-vita-eabi" --enable-fixed-point --disable-shared --enable-static && make -j2 && make install)
test -f "$VITASDK/arm-vita-eabi/lib/libspeexdsp.a"
# Report internal library SIMD symbols independently from our explicit NEON conversion.
arm-vita-eabi-nm "$VITASDK/arm-vita-eabi/lib/libvpx.a" > /tmp/vf-libvpx-symbols.txt
printf "libvpx defined NEON symbols: "
grep -Ec '[[:space:]][Tt][[:space:]].*_neon([[:space:]]|$)' /tmp/vf-libvpx-symbols.txt || true
git init -q /tmp/vita-toolchain
git -C /tmp/vita-toolchain fetch --depth 1 https://github.com/vitasdk/vita-toolchain.git fccf894c28651221d79de87b213f4cdc8f1e9104
git -C /tmp/vita-toolchain checkout --detach FETCH_HEAD
git -C /tmp/vita-toolchain submodule update --init --recursive --depth 1
curl -fL --retry 3 https://github.com/vitasdk/artifacts/releases/download/libelf-0.8.13/libelf-0.8.13.tar.gz -o /tmp/libelf.tar.gz
echo "591a9b4ec81c1f2042a97aa60564e0cb79d041c52faa7416acb38bc95bd2c76d  /tmp/libelf.tar.gz" | sha256sum -c -
tar -xf /tmp/libelf.tar.gz -C /tmp
(
  cd /tmp/libelf-0.8.13
  sed -i "s/AC_CHECK_SIZEOF(long long,0)/AC_CHECK_SIZEOF(long long,8)/" configure.in
  autoreconf -i
  CC=cc ./configure --prefix=/tmp/vita-deps --disable-shared --enable-static
  make -j2
  make install
)
export PKG_CONFIG_PATH=/tmp/vita-deps/lib/pkgconfig
CC=cc CXX=c++ cmake -S /tmp/vita-toolchain -B /tmp/vita-toolchain/build -DCMAKE_BUILD_TYPE=Release -DTOOLCHAIN_DEPS_DIR=/tmp/vita-deps -Dlibelf_LIBRARY=/tmp/vita-deps/lib/libelf.a -DUSE_BUNDLED_ENDIAN_H=ON
cmake --build /tmp/vita-toolchain/build --target vita-elf-create -j2
converter=/tmp/vita-toolchain/build/src/vita-elf-create
test -x "$converter"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVITA_ELF_CREATE="$converter"
 # Continue independent targets after an error to collect all portability failures in one run.
cmake --build build --target vitaflux -j4 -- -k
# Check the active main object calls the actual context handler.
main_obj="$(find build/CMakeFiles/vitaflux.dir/src -maxdepth 1 -type f \( -name main.c.obj -o -name main.c.o \) -print -quit)"
test -n "$main_obj" || { echo "Active VitaFlux main object missing"; exit 1; }
arm-vita-eabi-nm -u "$main_obj" > build/touch-main-symbols.txt
grep -E '[[:space:]]U[[:space:]]+browser_long_press$' build/touch-main-symbols.txt || { echo "Active main does not reference browser_long_press"; exit 1; }
arm-vita-eabi-nm build/vitaflux > build/rtc-symbols.txt
grep -E '[[:space:]][Tt][[:space:]]+browser_long_press$' build/rtc-symbols.txt || { echo "Linked long press handler missing"; exit 1; }
echo "Touch integration verified: active main calls linked browser_long_press."
# GCC weak gthread references do not extract archive members themselves.
for symbol in pthread_cancel pthread_once pthread_mutex_lock pthread_cond_wait pthread_cond_timedwait pthread_join pthread_key_create pthread_setspecific; do
  if ! grep -Eq "[[:space:]][TtWw][[:space:]]$symbol$" build/rtc-symbols.txt; then
    echo "RTC required pthread definition missing: $symbol"
    exit 1
  fi
done
arm-vita-eabi-readelf -r build/vitaflux > build/relocations.txt
cmake --build build -j2
