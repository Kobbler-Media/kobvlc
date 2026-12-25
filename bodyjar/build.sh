#!/usr/bin/env bash
# Builds bodyjar, which reads Blu-ray discs and runs their menus behind libbluray's C API, as a
# static library: <prefix>/{include,lib} with a pkg-config file, for VLC's bluray module.
#
#   bodyjar/build.sh <rust target> <prefix>
#
# Builds BODYJAR_COMMIT out of the checkout at BODYJAR_DIR, or the tree at BODYJAR_SRC as it
# stands. A static library needs no linker, so neither do the targets need their SDK.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# shellcheck source=../versions.env
source "$ROOT/versions.env"
WORK="${KOBVLC_WORK:-$ROOT/work}"
TARGET="$1"
PREFIX="$2"

if [ -z "${BODYJAR_SRC:-}" ]; then
  DIR="${BODYJAR_DIR:-$ROOT/../../bodyjar}"
  BODYJAR_SRC="$WORK/bodyjar-src"
  if [ "$(cat "$BODYJAR_SRC/.commit" 2>/dev/null)" != "$BODYJAR_COMMIT" ]; then
    rm -rf "$BODYJAR_SRC"
    mkdir -p "$BODYJAR_SRC"
    git -C "$DIR" archive "$BODYJAR_COMMIT" Cargo.toml Cargo.lock crates | tar -x -C "$BODYJAR_SRC"
    echo "$BODYJAR_COMMIT" > "$BODYJAR_SRC/.commit"
  fi
fi

LIBS="-lm"
case "$TARGET" in
  *-linux-android*) LIBS="-llog -ldl -lm" ;;
  *-linux-gnu) LIBS="-lgcc_s -lpthread -ldl -lm" ;;
esac
TARGET_DIR="$WORK/bodyjar-target"
# Panic messages name source files; keep the builder's home out of the library.
export RUSTFLAGS="${RUSTFLAGS:-} --remap-path-prefix=$BODYJAR_SRC=bodyjar --remap-path-prefix=${CARGO_HOME:-$HOME/.cargo}=cargo --remap-path-prefix=$HOME=home"
(cd "$BODYJAR_SRC" && cargo rustc --profile ship --locked -p bodyjar-bluray --lib --crate-type staticlib \
  --target "$TARGET" --target-dir "$TARGET_DIR")

mkdir -p "$PREFIX/include" "$PREFIX/lib/pkgconfig"
cp -R "$BODYJAR_SRC/crates/bodyjar-bluray/include/." "$PREFIX/include/"
cp "$TARGET_DIR/$TARGET/ship/libbluray.a" "$PREFIX/lib/"
version="$(sed -n 's/.*BLURAY_VERSION_STRING *"\(.*\)"/\1/p' "$PREFIX/include/libbluray/bluray-version.h")"
cat > "$PREFIX/lib/pkgconfig/libbluray.pc" <<PC
prefix=\${pcfiledir}/../..

Name: libbluray
Description: Blu-ray discs and their menus, by bodyjar
Version: $version
Libs: -L\${prefix}/lib -lbluray $LIBS
Cflags: -I\${prefix}/include
PC
echo "built bodyjar for $TARGET into $PREFIX"
