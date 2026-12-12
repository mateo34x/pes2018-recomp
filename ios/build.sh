#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd -P)
build=${1:-"$root/build-ios"}
mkdir -p "$build"
build=$(cd "$build" && pwd -P)
deps=${PES_IOS_DEPS:-"$build/deps"}
mode=${PES_IOS_MOLTENVK_MODE:-moltenvk-release}
minimum=16.0
scope=${PES_IOS_BUILD_SCOPE:-all}
case "$scope" in
    all|app|sdl) ;;
    *) echo "PES_IOS_BUILD_SCOPE debe ser all, app o sdl." >&2; exit 2 ;;
esac

xcodebuild -version
sdk=$(xcrun --sdk iphoneos --show-sdk-version)
printf 'iPhoneOS SDK %s, deployment target iOS %s\n' "$sdk" "$minimum"
# MoltenVK 1.4.2 couples to the current Apple SDK. Use Xcode 26.x or newer.
if [[ ${sdk%%.*} -lt 26 ]]; then
    echo "Selecciona Xcode con SDK iPhoneOS 26 o posterior." >&2
    exit 1
fi

device_args=(-G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos
             -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET="$minimum"
             -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO)

if [[ "$scope" != sdl ]]; then
    "$root/ios/dependencies.sh" "$deps" "$mode"
    deps=$(cd "$deps" && pwd -P)
    molten="$deps/MoltenVK"
    if [[ "$mode" == moltenvk-source ]]; then
        molten="$deps/MoltenVK-source/Package/Latest"
    fi

    cmake -S "$deps/glslang" -B "$build/glslang" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DENABLE_OPT=OFF -DENABLE_HLSL=OFF -DGLSLANG_TESTS=OFF
    cmake --build "$build/glslang" --target glslang-standalone --parallel

    xenon="$root/third_party/XenonRecomp"
    cmake -S "$xenon" -B "$build/xenon" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    cmake --build "$build/xenon" --target XenonAnalyse XenonRecomp --parallel
    python3 "$root/tests/ppc_fixture/generate.py" "$build/ppc-fixture" \
        "$build/xenon/XenonAnalyse/XenonAnalyse" "$build/xenon/XenonRecomp/XenonRecomp" \
        "$xenon/XenonUtils/ppc_context.h"
    fixture="$build/ppc-fixture/generated"

    cmake -S "$root/tests" -B "$build/tests" -G Ninja \
        -DPES_GUEST_FIXTURE_DIR="$fixture" -DCMAKE_CXX_COMPILER=clang++ \
        -DVulkan_INCLUDE_DIR="$molten/MoltenVK/include"
    cmake --build "$build/tests" --parallel
    ctest --test-dir "$build/tests" --output-on-failure

    cmake -S "$root/ios" -B "$build/app" "${device_args[@]}" \
        -DMOLTENVK_ROOT="$molten" -DPES_GUEST_FIXTURE_DIR="$fixture" -DGLSLANG_VALIDATOR="$build/glslang/StandAlone/glslang"
    cmake --build "$build/app" --config Release --target PES2018-iOS --parallel
    python3 "$root/ios/package.py" "$build/app/Release-iphoneos/PES2018-iOS.app" "$build/artifacts"
fi

if [[ "$scope" != app ]]; then
    "$root/ios/dependencies.sh" "$deps" sdl-only
    deps=$(cd "$deps" && pwd -P)
    # Exercise the future runtime's SDL dependency separately; UIKit owns the
    # current app's entry point, window, and input.
    cmake -S "$deps/SDL" -B "$build/sdl" "${device_args[@]}" -DSDL_STATIC=ON -DSDL_SHARED=OFF \
        -DSDL_TESTS=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_EXAMPLES=OFF
    cmake --build "$build/sdl" --config Release --target SDL3-static --parallel -- -quiet
    test -f "$build/sdl/Release-iphoneos/libSDL3.a"
fi
