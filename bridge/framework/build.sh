#!/usr/bin/env bash
# Build WelcomeHub.elf (FreeBSD x86-64 PIE) with the PS5 Payload SDK and package widgets.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SDK_ROOT="$(cd "$HERE/.." && pwd)"
REPO_ROOT="$(cd "$SDK_ROOT/.." && pwd)"
DELTAS="${1:-$SDK_ROOT/out/deltas}"
LOADER="$SDK_ROOT/out/loader.min.js"

export PS5_PAYLOAD_SDK="${PS5_PAYLOAD_SDK:-$HOME/ps5-payload-sdk}"
export LLVM_CONFIG="${LLVM_CONFIG:-$HOME/bin/llvm-config}"
CC="$PS5_PAYLOAD_SDK/bin/prospero-clang"

[ -x "$CC" ] || { echo "ERROR: compiler not found at $CC" >&2; exit 1; }
[ -f "$DELTAS/deltas.S" ] && [ -f "$DELTAS/deltas.h" ] || { echo "ERROR: missing deltas.S/deltas.h in $DELTAS" >&2; exit 1; }
[ -f "$LOADER" ] || { echo "ERROR: missing minified loader at $LOADER (run node bridge/tools/build_loader.js)" >&2; exit 1; }

mkdir -p "$SDK_ROOT/out"
BUILD="$(mktemp -d)"
trap 'rm -rf "$BUILD"' EXIT

cp "$HERE"/*.c "$HERE"/*.h "$HERE"/embed.S "$HERE"/store.html "$BUILD"/
cp "$REPO_ROOT/activator/wh_db.c" "$REPO_ROOT/activator/wh_db.h" "$BUILD"/
cp "$REPO_ROOT/activator/wh_signin.c" "$REPO_ROOT/activator/wh_signin.h" "$BUILD"/
cp "$REPO_ROOT/activator/wh_playtime.c" "$REPO_ROOT/activator/wh_playtime.h" "$BUILD"/
cp "$REPO_ROOT/activator/wh_games.c" "$REPO_ROOT/activator/wh_games.h" "$BUILD"/
cp "$REPO_ROOT/activator/wh_captures.c" "$REPO_ROOT/activator/wh_captures.h" "$BUILD"/
cp "$REPO_ROOT/third_party/npdat/npdat_auth.h" "$REPO_ROOT/third_party/npdat/npdat_config.h" "$BUILD"/
cp "$REPO_ROOT/third_party/sqlite/sqlite3.c" "$REPO_ROOT/third_party/sqlite/sqlite3.h" "$BUILD"/
cp "$DELTAS/deltas.S" "$DELTAS/deltas.h" "$BUILD"/
for d in "$DELTAS"/fw*.delta; do
  if [ -f "$d" ]; then
    cp "$d" "$BUILD"/
    echo "embedded $(basename "$d") = $(stat -c %s "$d") bytes"
  fi
done
cp "$LOADER" "$BUILD/loader.min.js"

(
  cd "$BUILD"
  "$CC" -Wall -g -o WelcomeHub.elf \
    main.c util.c remote.c hookpoint.c prelude.c server.c install.c \
    bridge.c game.c hubpatch.c hubauto.c wh_db.c wh_signin.c wh_playtime.c wh_games.c wh_captures.c sqlite3.c \
    embed.S deltas.S \
    -lSceUserService -lSceSystemService -lSceRegMgr -lkernel_sys
)

OUT_ELF="$SDK_ROOT/out/WelcomeHub.elf"
cp "$BUILD/WelcomeHub.elf" "$OUT_ELF"
[ -s "$OUT_ELF" ] || { echo "ERROR: output ELF is empty" >&2; exit 1; }

# Validate generated ELF header (ELF64, x86-64, PIE/DYN)
if command -v readelf >/dev/null 2>&1; then
  ELF_HDR="$(readelf -h "$OUT_ELF")"
  echo "$ELF_HDR" | grep -q "ELF64" || { echo "ERROR: WelcomeHub.elf is not ELF64" >&2; exit 1; }
  echo "$ELF_HDR" | grep -q "Advanced Micro Devices X86-64" || { echo "ERROR: WelcomeHub.elf is not x86-64" >&2; exit 1; }
  echo "$ELF_HDR" | grep -q "DYN" || { echo "ERROR: WelcomeHub.elf is not PIE (DYN)" >&2; exit 1; }
fi
echo "OK -> out/WelcomeHub.elf ($(stat -c %s "$OUT_ELF") bytes)"

# Package and verify each widget archive as out/<id>.zip
if [ -d "$SDK_ROOT/widgets" ]; then
  for d in "$SDK_ROOT"/widgets/*/; do
    [ -d "$d" ] || continue
    id="$(basename "$d")"
    [ -f "$d/config.json" ] && [ -f "$d/widget.js" ] || { echo "ERROR: widget $id missing config.json or widget.js" >&2; exit 1; }
    zip_out="$SDK_ROOT/out/$id.zip"
    rm -f "$zip_out"
    ( cd "$SDK_ROOT/widgets" && zip -qr "$zip_out" "$id" )
    python3 - "$zip_out" "$id" <<'PY'
import json, sys, zipfile
zpath, wid = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(zpath, "r") as z:
    bad = z.testzip()
    assert bad is None, f"corrupt member {bad} in {zpath}"
    names = {n.split("/")[-1]: n for n in z.namelist() if not n.endswith("/")}
    assert "config.json" in names and "widget.js" in names, f"missing required files in {zpath}"
    cfg = json.loads(z.read(names["config.json"]).decode("utf-8"))
    assert cfg.get("id") == wid, f"config.json id mismatch in {zpath}: {cfg.get('id')} != {wid}"
    if cfg.get("glyph"):
        assert cfg["glyph"] in names, f"missing glyph {cfg['glyph']} in {zpath}"
PY
    echo "OK -> out/$id.zip (verified)"
  done
fi
