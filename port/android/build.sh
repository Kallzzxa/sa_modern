#!/usr/bin/env bash
# Builds the arm64 APK: port/android/build.sh. Needs ANDROID_HOME, ANDROID_NDK (r27), cmake, ninja, git, JDK 17.
# Everything goes in build/android/. FFmpeg isn't built: no intro movies and no user tracks.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
work=$root/build/android
prefix=$work/prefix
mkdir -p "$work" "$prefix/lib/pkgconfig"

fetch() {  # folder, repository, tag
    [ -d "$work/$1" ] || git clone -q --depth 1 --branch "$3" "$2" "$work/$1"
}
fetch SDL https://github.com/libsdl-org/SDL release-2.32.8
fetch openal https://github.com/kcat/openal-soft 1.23.1
fetch ogg https://github.com/xiph/ogg v1.3.5
fetch vorbis https://github.com/xiph/vorbis v1.3.7

common=(-G Ninja -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake"
        -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_shared
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib
        -DCMAKE_FIND_ROOT_PATH="$prefix" -DCMAKE_POLICY_VERSION_MINIMUM=3.5)

dependency() {  # folder, options
    local name=$1
    shift
    cmake -S "$work/$name" -B "$work/$name-build" "${common[@]}" "$@"
    cmake --build "$work/$name-build"
    cmake --install "$work/$name-build"
}
dependency SDL -DSDL_SHARED=ON -DSDL_STATIC=OFF
dependency ogg -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON
dependency vorbis -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON
dependency openal -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_INSTALL_CONFIG=OFF

cat > "$prefix/lib/pkgconfig/glesv2.pc" <<PC
Name: glesv2
Description: Android's OpenGL ES 2
Version: 2.0
Libs: -lGLESv2 -lEGL
PC

export PKG_CONFIG_LIBDIR=$prefix/lib/pkgconfig
unset PKG_CONFIG_PATH
cmake -S "$root/port/linux" -B "$work/game" "${common[@]}" -DGTASA_PORT_WINDOW=sdl2 -DGTASA_PORT_RENDERER=gles2 \
    -DGTASA_PORT_AUDIO=openal -DGTASA_PORT_VULKAN=off -DGTASA_PORT_MOVIES=null -DGTASA_PORT_USERTRACKS=null
# -k 0: every error in one run
cmake --build "$work/game" -- -k 0

apk=$work/apk
rm -rf "$apk"
cp -r "$work/SDL/android-project" "$apk"
rm -rf "$apk/app/jni" "$apk/app/src/main/res"
cp "$root/port/android/app/build.gradle" "$apk/app/build.gradle"
cp -r "$root/port/android/app/src/main/." "$apk/app/src/main/"
libs=$apk/app/src/main/jniLibs/arm64-v8a
mkdir -p "$libs"
cp "$work/game/libmain.so" "$prefix/lib/libSDL2.so" "$prefix/lib/libopenal.so" "$libs/"
cp "$ANDROID_NDK"/toolchains/llvm/prebuilt/*/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so "$libs/"
(cd "$apk" && ./gradlew --no-daemon assembleDebug)
cp "$apk/app/build/outputs/apk/debug/app-debug.apk" "$work/sa-modern.apk"
echo "APK: $work/sa-modern.apk"
