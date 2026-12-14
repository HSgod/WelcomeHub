#!/usr/bin/env bash
# Build the Welcome Hub payload ELFs (FreeBSD PIE) with the PS5 payload SDK.
#   bash framework/build.sh [deltas dir]   (default: ../out/deltas)
# The deltas (one per supported firmware) and their table come from (node side):
#   node tools/build_deltas.js      # tools/fidmaps/*.json + hub dumps in dumps/
# Outputs:
#   out/wh_bridge.elf   framework installer (slot-2 hook + loader + bridge deltas)
#   out/wh_kill.elf     SIGKILL SceShellUI -> respawn (hub reload; used by whctl reload)
#   out/<id>.zip        one archive per sample-widgets/<id> folder
# Full chain (run the node + python steps first, then this):
#   node tools/build_deltas.js
#   node tools/build_loader.js
#   python tools/gen_detour.py framework/wh_detour.h
# Paths resolve relative to this script. Toolchain: scripts/setup_toolchain.sh.
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SDK_ROOT="$(cd "$HERE/.." && pwd)"
DELTAS="${1:-$SDK_ROOT/out/deltas}"
LOADER="$SDK_ROOT/out/loader.min.js"
export PS5_PAYLOAD_SDK="${PS5_PAYLOAD_SDK:-$HOME/ps5-payload-sdk}"
export LLVM_CONFIG="${LLVM_CONFIG:-$HOME/bin/llvm-config}"
CC="$PS5_PAYLOAD_SDK/bin/prospero-clang"
[ -f "$DELTAS/deltas.S" ] && [ -f "$DELTAS/deltas.h" ] || { echo "MISSING bridge deltas in $DELTAS (node tools/build_deltas.js)"; exit 1; }
[ -f "$LOADER" ] || { echo "MISSING minified loader: $LOADER (node tools/build_loader.js)"; exit 1; }
mkdir -p "$SDK_ROOT/out"
BUILD="$(mktemp -d)"
REPO_ROOT="$(cd "$SDK_ROOT/.." && pwd)"
cp "$HERE"/*.c "$HERE"/*.h "$HERE"/embed.S "$HERE"/store.html "$BUILD"/
cp "$REPO_ROOT/activator/wh_db.c" "$REPO_ROOT/activator/wh_db.h" "$BUILD"/
cp "$REPO_ROOT/activator/wh_signin.c" "$REPO_ROOT/activator/wh_signin.h" "$BUILD"/
cp "$REPO_ROOT/third_party/npdat/npdat_auth.h" "$REPO_ROOT/third_party/npdat/npdat_config.h" "$BUILD"/
cp "$REPO_ROOT/third_party/sqlite/sqlite3.c" "$REPO_ROOT/third_party/sqlite/sqlite3.h" "$BUILD"/
cp "$DELTAS"/deltas.S "$DELTAS"/deltas.h "$BUILD"/
for d in "$DELTAS"/fw*.delta; do [ -f "$d" ] && cp "$d" "$BUILD"/; done
cp "$LOADER" "$BUILD"/loader.min.js                                     # embed.S .incbin name
for d in "$BUILD"/fw*.delta; do [ -f "$d" ] && echo "embedded $(basename "$d") = $(stat -c %s "$d") bytes"; done
rc=0
( cd "$BUILD"
  "$CC" -Wall -g -o WelcomeHub.elf main.c util.c remote.c hookpoint.c \
        prelude.c server.c install.c bridge.c game.c hubpatch.c hubauto.c \
        wh_db.c wh_signin.c sqlite3.c embed.S deltas.S \
        -lSceUserService -lSceSystemService -lSceRegMgr -lkernel_sys 2>&1 | tail -15 )
if [ -f "$BUILD/WelcomeHub.elf" ]; then
  cp "$BUILD/WelcomeHub.elf" "$SDK_ROOT/out/WelcomeHub.elf"
  echo "OK -> out/WelcomeHub.elf ($(stat -c %s "$SDK_ROOT/out/WelcomeHub.elf") bytes)"
else
  echo "BUILD FAILED: WelcomeHub.elf"
  rc=1
fi
rm -rf "$BUILD"
# Package each widget as out/<id>.zip (the release asset users drop on the console).
if [ -d "$SDK_ROOT/widgets" ]; then
  for d in "$SDK_ROOT"/widgets/*/; do
    [ -d "$d" ] || continue
    id="$(basename "$d")"
    rm -f "$SDK_ROOT/out/$id.zip"
    if command -v zip >/dev/null 2>&1; then
      ( cd "$SDK_ROOT/widgets" && zip -qr "$SDK_ROOT/out/$id.zip" "$id" )
    else
      ( cd "$SDK_ROOT/widgets" && python3 - "$id" "$SDK_ROOT/out/$id.zip" <<'PY'
import os, sys, zipfile
name, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for root, _, files in os.walk(name):
        for f in files:
            z.write(os.path.join(root, f))
PY
      )
    fi
    echo "OK -> out/$id.zip"
  done
else
  echo "skip widget zips (no sample-widgets/)"
fi
exit $rc
