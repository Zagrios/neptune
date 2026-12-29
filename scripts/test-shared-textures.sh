#!/bin/bash
# Native guest-side regression test, with no Wine prefix or render server.
# Optionally set SANITIZE=address,undefined or SANITIZE=thread.
set -euo pipefail
cd "$(dirname "$0")/../mesa/src/virtio/neptune"
out=$(mktemp -d "${TMPDIR:-/tmp}/npt-shared-textures.XXXXXXXX")
trap 'rm -rf "$out"' EXIT

# Keep only the reachable parts of the guest driver.
flags=(-O1 -g -pthread -DHAVE_PTHREAD -DHAVE_STRUCT_TIMESPEC -DHAVE_TIMESPEC_GET)
case "$(uname -s)" in
  Darwin) flags+=("-Wl,-dead_strip") ;;
  *)      flags+=(-ffunction-sections -fdata-sections "-Wl,--gc-sections") ;;
esac
if [[ -n "${SANITIZE:-}" ]]; then
  flags+=("-fsanitize=$SANITIZE" -fno-sanitize-recover=all)
fi
"${CC:-clang}" "${flags[@]}" -I. -I../.. -I../../../include \
  tests/test_shared_textures.c ../../c11/impl/threads_posix.c -o "$out/test"
"$out/test"
