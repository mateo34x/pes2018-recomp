#!/usr/bin/env bash
set -euo pipefail

deps=${1:?Uso: ios/dependencies.sh directorio_de_dependencias [moltenvk-source]}
mkdir -p "$deps"
deps=$(cd "$deps" && pwd -P)
molten_commit=db66022459ffb663aa2b50f6b018bc2e124f5edf
molten_sha=b5d947b1660e6e9fed40b9cd2387e160aaab9e80b775c0cef7e14059405178c1
sdl_commit=a8589a84226a6202831a3d49ff4edda4acab9acd
glslang_commit=1062752a891c95b2bfeed9e356562d88f9df84ac

checkout() {
    local name=$1 url=$2 commit=$3 directory
    directory="$deps/$name"
    if [[ ! -e "$directory" ]]; then
        git init -q "$directory"
        git -C "$directory" remote add origin "$url"
    fi
    if ! git -C "$directory" cat-file -e "$commit^{commit}" 2>/dev/null; then
        git -C "$directory" fetch --depth 1 "$url" "$commit"
    fi
    git -C "$directory" checkout --quiet --detach "$commit"
    [[ $(git -C "$directory" rev-parse HEAD) == "$commit" ]]
}

mode=${2:-moltenvk-release}
case "$mode" in
    moltenvk-release)
        archive="$deps/MoltenVK-ios.tar"
        if [[ -f "$archive" ]] && ! (cd "$deps" && printf '%s  %s\n' "$molten_sha" MoltenVK-ios.tar | shasum -a 256 -c -); then
            rm -f "$archive"
        fi
        if [[ ! -f "$archive" ]]; then
            download=$(mktemp "$deps/MoltenVK-ios.XXXXXXXX")
            trap 'rm -f "$download"' EXIT
            curl --fail --location --silent --show-error --retry 3 -o "$download" \
                https://github.com/KhronosGroup/MoltenVK/releases/download/v1.4.2/MoltenVK-ios.tar
            printf '%s  %s\n' "$molten_sha" "$download" | shasum -a 256 -c -
            mv "$download" "$archive"
        fi
        tar -xf "$archive" -C "$deps"
        ;;
    moltenvk-source)
        checkout MoltenVK-source https://github.com/KhronosGroup/MoltenVK.git "$molten_commit"
        (cd "$deps/MoltenVK-source" && ./fetchDependencies --ios && make ios)
        ;;
    sdl-only)
        ;;
    *)
        echo "Modo de dependencias inválido." >&2
        exit 2
        ;;
esac

checkout SDL https://github.com/libsdl-org/SDL.git "$sdl_commit"
if [[ "$mode" != sdl-only ]]; then
    checkout glslang https://github.com/KhronosGroup/glslang.git "$glslang_commit"
fi
