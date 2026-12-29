#!/bin/bash
# Headless integration test on macOS. Run build-client.sh and build-server.sh
# first, or set NPT_CLIENT and NPT_SERVER to prebuilt DLL and server folders.
# VOILE points to a Voile release (the parent of linux/). Use NPT_DXMT
# if specified, otherwise the local DXMT build, then VOILE's framework.
# NPT_BACKEND=d3dmetal uses Voile's x86_64 server build and Rosetta.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
release=${VOILE:-"$HOME/Library/Application Support/com.zagrios.obelisk/Voile/current"}
runtime="$release/linux"
client=${NPT_CLIENT:-"$root/build/client/src/virtio/neptune"}
backend=${NPT_BACKEND:-dxmt}
case "$backend" in
  dxmt)
    server=${NPT_SERVER:-"$root/build/prefix"}
    library="$root/../build/linux/obj/dxmt/src/dxmt-native/libdxmt-native.dylib"
    if [[ ! -f $library ]]; then
      library="$runtime/graphics/dxmt-native.framework/Versions/A/dxmt-native"
    fi
    library=${NPT_DXMT:-"$library"}
    ;;
  d3dmetal)
    server=${NPT_SERVER:-"$root/../build/linux/obj/neptune-x86_64/prefix"}
    library="$runtime/graphics/x86_64/lib/libd3dmetal-native.dylib"
    export D3DMETAL_FRAMEWORK_PATH="$release/lib/external/D3DMetal.framework"
    ;;
  *)
    echo "Expected NPT_BACKEND=dxmt or NPT_BACKEND=d3dmetal" >&2
    exit 2
    ;;
esac
toolchain=${LLVM_MINGW:-"$root/../build/toolchain/llvm-mingw"}
tmp=$(mktemp -d /private/tmp/npt-devices.XXXXXXXX)
pid=
cleanup() {
  if [[ -n $pid ]]; then
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
  fi
  rm -rf "$tmp"
}
trap cleanup EXIT
mkdir -p "$tmp"/{home/prefix,game,sockets}
"$toolchain/bin/x86_64-w64-mingw32-clang" -O2 -Wall -Wextra -Werror \
  "$root/mesa/src/virtio/neptune/tests/shared_texture_devices.c" \
  -o "$tmp/game/devices.exe" -ld3d11 -ldxgi -ldxguid
cp "$client"/{d3d11,dxgi}.dll "$tmp/game/"

DXMT_LOG_PATH=none DXMT_SHADER_CACHE_PATH="$tmp/cache" \
  RENDER_SERVER_EXEC_PATH="$server/libexec/virgl_render_server" \
  NPT_BACKEND="$backend" NPT_D3D11_LIBRARY_PATH="$library" NPT_DXGI_LIBRARY_PATH="$library" \
  "$server/bin/virgl_test_server" --no-virgl --no-fork --multi-clients \
  --socket-path "$tmp/sockets/vtest.sock" >"$tmp/server.log" 2>&1 &
pid=$!
for _ in {1..100}; do
  [[ -S "$tmp/sockets/vtest.sock" ]] && break
  kill -0 "$pid" 2>/dev/null || break
  sleep 0.05
done
if [[ ! -S "$tmp/sockets/vtest.sock" ]]; then
  cat "$tmp/server.log" >&2
  exit 1
fi

export FEXDARWIN_LKD=1 FEXDARWIN_ROOT="$runtime/root" FEXDARWIN_ROOT_RO=1
export FEXDARWIN_BIND="/opt/wine=$runtime/wine:ro;/opt/obelisk=$runtime/guest:ro;\
/home/user=$tmp/home;/opt/game=$tmp/game:ro;/run/obelisk=$tmp/sockets"
# The guest shell saves Wine's exit status before waiting for wineserver.
# shellcheck disable=SC2016
if ! "$runtime/engine/run-with-timeout.sh" 90 "$runtime/engine/fexdarwin-run" \
  --cwd /opt/game --env HOME=/home/user --env USER=user --env LOGNAME=user \
  --env PATH=/opt/wine/bin:/usr/bin:/bin --env LANG=en_US.UTF-8 \
  --env WINEPREFIX=/home/user/prefix --env WINEARCH=win64 --env WINEDEBUG=-all \
  --env 'WINEDLLOVERRIDES=mscoree,mshtml=;winemenubuilder.exe=d;d3d11,dxgi=n' \
  --env VTEST_SOCKET_NAME=/run/obelisk/vtest.sock --env NPT_DEBUG=force_vtest \
  /bin/sh -c 'wineserver -p0; wine /opt/game/devices.exe; result=$?; wineserver -w; exit "$result"' \
  >"$tmp/test.log" 2>&1 || ! grep -q '^DONE  all shared texture checks passed' "$tmp/test.log"; then
  tail -n 15 "$tmp/server.log" >&2
  grep -Ev '^(PASS|FAIL)  ' "$tmp/test.log" | tail -n 40 >&2 || true
  grep -E '^(PASS|FAIL)  ' "$tmp/test.log" >&2 || true
  exit 1
fi
grep '^PASS  ' "$tmp/test.log"
