#!/usr/bin/env bash
# Builds the libvlc-all AAR: VideoLAN's libvlcjni at the pinned commit and VLC at
# VLC_COMMIT, with patches/ on top, compiled in VideoLAN's own Android image against their
# prebuilt contribs, then laid out as a Maven repository under work/maven.
#
#   android/build.sh                 every ABI
#   android/build.sh arm64 arm       just those (an AAR for testing on those devices)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# shellcheck source=../versions.env
source "$ROOT/versions.env"
WORK="${KOBVLC_WORK:-$ROOT/work}"
JNI="$WORK/libvlcjni"
VLC="$JNI/vlc"
ABIS=("$@")
[ ${#ABIS[@]} -gt 0 ] || ABIS=(arm64 arm x86 x86_64)
JAVA_HOME="${KOBVLC_JAVA_HOME:-/usr/lib/jvm/java-21-openjdk}"
GIT_AS_BUILD=(git -c user.name=kobvlc -c user.email=kobvlc@build.invalid -c commit.gpgsign=false)

declare -A TRIPLETS=(
  [arm64]=aarch64-linux-android [arm]=arm-linux-androideabi
  [x86]=i686-linux-android [x86_64]=x86_64-linux-android
)
declare -A RUST_TARGETS=(
  [arm64]=aarch64-linux-android [arm]=thumbv7neon-linux-androideabi
  [x86]=i686-linux-android [x86_64]=x86_64-linux-android
)

mkdir -p "$WORK"

# libvlcjni, reset to the pin with our patches applied. The VLC patches join its own
# series, after upstream's, so the lot applies in order below.
[ -d "$JNI/.git" ] || git clone -q "$LIBVLCJNI_URL" "$JNI"
git -C "$JNI" cat-file -e "$LIBVLCJNI_COMMIT" 2>/dev/null || git -C "$JNI" fetch -q origin "$LIBVLCJNI_COMMIT"
# A run that stopped on a patch that no longer applies leaves the series half applied.
git -C "$JNI" am --abort 2>/dev/null || true
git -C "$JNI" reset -q --hard "$LIBVLCJNI_COMMIT"
git -C "$JNI" clean -qfd -- libvlc/patches
"${GIT_AS_BUILD[@]}" -C "$JNI" am -q "$ROOT"/patches/libvlcjni/*.patch
for p in "$ROOT"/patches/vlc/*.patch; do
  cp "$p" "$JNI/libvlc/patches/kob-$(basename "$p")"
done

# VLC at VLC_COMMIT, the one the desktop build uses, rather than libvlcjni's
# VLC_TESTED_HASH. An existing tree is reset rather than recloned, so only the files the
# patches touch are rebuilt.
[ -d "$VLC/.git" ] || git clone -q --no-checkout "$VLC_URL" "$VLC"
git -C "$VLC" cat-file -e "$VLC_COMMIT" 2>/dev/null || git -C "$VLC" fetch -q origin "$VLC_COMMIT"
git -C "$VLC" am --abort 2>/dev/null || true
git -C "$VLC" reset -q --hard "$VLC_COMMIT"
# VideoLAN names its contribs after the last commit that touched them, so ahead of our patches.
CONTRIB_SHA="$(cd "$VLC" && extras/ci/get-contrib-sha.sh android)"
"${GIT_AS_BUILD[@]}" -C "$VLC" am -q --message-id "$JNI"/libvlc/patches/*.patch

BUILD_IMAGE="$(sed -n 's/^ *image: *//p' "$JNI/buildsystem/gitlab/.gitlab-ci.yml" | head -n1)"
[ -n "$BUILD_IMAGE" ] || { echo "no build image in libvlcjni's CI file" >&2; exit 1; }

BLACKLIST_EXTRA="$(grep -vE '^\s*(#|$)' "$ROOT/modules-blacklist" | tr '\n' ' ')"

for abi in "${ABIS[@]}"; do
  triplet="${TRIPLETS[$abi]}"
  "$ROOT/bodyjar/build.sh" "${RUST_TARGETS[$abi]}" "$WORK/bluray/android-$abi"
  # make does not see that the library changed.
  rm -f "$VLC/build-android-$triplet/modules/liblibbluray_plugin.la"
  docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp \
    -e VLC_PREBUILT_CONTRIBS_URL="https://artifacts.videolan.org/vlc/android-$abi/vlc-contrib-$triplet-$CONTRIB_SHA.tar.zst" \
    -e VLC_MODULE_BLACKLIST_EXTRA="$BLACKLIST_EXTRA" \
    -e BLURAY_PREFIX=/bluray -v "$WORK/bluray/android-$abi:/bluray:ro" \
    -v "$JNI:/src" -w /src "$BUILD_IMAGE" \
    ./buildsystem/compile-libvlc.sh -a "$abi" --release --with-prebuilt-contribs
done

# ndk-build copies the NDK's C++ runtime with its debug info, 8 of its 9 MB.
docker run --rm -u "$(id -u):$(id -g)" -v "$JNI/libvlc/jni/libs:/libs" "$BUILD_IMAGE" \
  sh -euc '"$ANDROID_NDK"/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip --strip-unneeded /libs/*/libc++_shared.so'

# The image's SDK lacks the platform libvlcjni compiles against and cannot be written to,
# so the AAR is packaged on the host. AGP's jlink step fails under JDK 22+.
JAVA_HOME="$JAVA_HOME" "$ROOT/gradlew" -q -p "$JNI" :libvlc:assembleRelease

OUT="$WORK/maven/${GROUP//.//}/$ARTIFACT/$VERSION"
mkdir -p "$OUT"
cp "$JNI/libvlc/build/outputs/aar/libvlc-release.aar" "$OUT/$ARTIFACT-$VERSION.aar"
sed -e "s/@GROUP@/$GROUP/" -e "s/@ARTIFACT@/$ARTIFACT/" -e "s/@VERSION@/$VERSION/" -e "s/@BODYJAR_VERSION@/$BODYJAR_VERSION/" \
  "$ROOT/android/pom.xml.in" > "$OUT/$ARTIFACT-$VERSION.pom"
sed -e "s/@GROUP@/$GROUP/" -e "s/@ARTIFACT@/$ARTIFACT/" -e "s/@VERSION@/$VERSION/" -e "s/@BODYJAR_VERSION@/$BODYJAR_VERSION/" \
  "$ROOT/android/ivy.xml.in" > "$OUT/ivy-$VERSION.xml"
(cd "$OUT" && for f in *.aar *.pom; do sha1sum "$f" | cut -d' ' -f1 > "$f.sha1"; done)

echo "built $GROUP:$ARTIFACT:$VERSION ($(du -h "$OUT/$ARTIFACT-$VERSION.aar" | cut -f1)) for ${ABIS[*]}"
