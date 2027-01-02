#!/bin/bash
# Builds the torrent engine (libtorrent) for exactly this Mac: for its processor, without what isn't used, and with the changes in this folder.
# The last line says where it is. It's kept, so this only takes a minute when something about it has changed.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; export PATH="/opt/homebrew/bin:$PATH"; V="$(cat "$HERE/version")"
KEY="$V-$( (cat "$HERE"/*.patch "$HERE/build.sh"; sysctl -n machdep.cpu.brand_string; clang --version; brew list --versions boost openssl@3) | shasum | cut -c1-12)"
OUT="$HOME/.qbt-engine/$KEY"
if [ ! -f "$OUT/done" ]; then
  W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
  git -c advice.detachedHead=false clone -q --depth 1 --branch "$V" https://github.com/arvidn/libtorrent "$W/src"
  cd "$W/src"; git submodule --quiet update --init --depth 1 deps/try_signal
  for p in "$HERE"/*.patch; do git apply "$p"; done
  # without WebTorrent: it looks for ways out on every network there is, also past the VPN
  cmake -S . -B "$W/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=20 -DCMAKE_CXX_FLAGS="-mcpu=native" -DBUILD_SHARED_LIBS=OFF -Dwebtorrent=OFF \
    -DCMAKE_PREFIX_PATH="$(brew --prefix openssl@3);$(brew --prefix boost)" -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)" -DCMAKE_INSTALL_PREFIX="$OUT" > "$W/log" 2>&1 || { tail -20 "$W/log"; exit 1; }
  cmake --build "$W/build" >> "$W/log" 2>&1 || { grep -E "error" "$W/log" | head -20; exit 1; }
  rm -rf "$OUT"; cmake --install "$W/build" >> "$W/log" 2>&1; touch "$OUT/done"
  # the ones before aren't needed any more, except the last one
  ls -dt "$HOME/.qbt-engine"/*/ | tail -n +3 | while read -r d; do rm -rf "$d"; done
fi
echo "$OUT"
