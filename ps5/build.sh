#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
: "${PS5_REXGLUE_TEMPLATE:?Set PS5_REXGLUE_TEMPLATE to your template checkout}"
: "${PS5_PAYLOAD_SDK:?Set PS5_PAYLOAD_SDK to the installed payload SDK}"
: "${PS5_VULKAN_DIR:?Set PS5_VULKAN_DIR to the prepared RADV checkout}"
: "${REXGLUE_SRC:?Set REXGLUE_SRC to the patched ReXGlue checkout}"
: "${REXGLUE_PS5_BUILD:?Set REXGLUE_PS5_BUILD to its PS5 build directory}"
build=${COD3_BUILD_DIR:-"$root/build/ps5"}
template="$build/template"
pin=c91ff84b7f2cbe3884670fceed8dc924724e04cb
mkdir -p "$build"
if [[ ! -d "$template/.git" ]]; then
    if [[ -e "$template/CMakeLists.txt" ]]; then
        # Keep an existing build's template files and incremental objects.
        git init -q "$template"
        git -C "$template" fetch -q --update-shallow "$PS5_REXGLUE_TEMPLATE" "$pin"
        git -C "$template" reset --mixed -q "$pin"
    else
        git clone --quiet --no-checkout --no-hardlinks "$PS5_REXGLUE_TEMPLATE" "$template"
        git -C "$template" switch --quiet --detach "$pin"
    fi
fi
[[ $(git -C "$template" rev-parse HEAD) == "$pin" ]] || {
    printf 'Unexpected template revision in %s\n' "$template" >&2
    exit 1
}
if original_remote=$(git -C "$PS5_REXGLUE_TEMPLATE" config --get remote.origin.url); then
    if git -C "$template" config --get remote.origin.url >/dev/null; then
        git -C "$template" remote set-url origin "$original_remote"
    else
        git -C "$template" remote add origin "$original_remote"
    fi
fi
# The template's package step reads notices from these sibling checkouts.
stack=$(cd -- "$PS5_REXGLUE_TEMPLATE/.." && pwd)
for dependency in PS5_PayloadSDK PS5_Mesa; do
    if [[ ! -d "$build/$dependency" ]]; then
        [[ -d "$stack/$dependency/.git" || -f "$stack/$dependency/.git" ]] || {
            printf 'Missing notices checkout %s\n' "$stack/$dependency" >&2
            exit 1
        }
        ln -s "$stack/$dependency" "$build/$dependency"
    fi
done
export PS5_CLANG=${PS5_CLANG:-clang-21}
patch_runtime_source() {
    local source=$1 patch_file=$2 destination="$build/title/$3"
    mkdir -p "$(dirname "$destination")"
    patch --batch --forward --fuzz=0 --silent --output="$destination.new" \
        "$REXGLUE_SRC/$source" < "$root/ps5/$patch_file"
    if cmp -s "$destination.new" "$destination"; then
        rm "$destination.new"
    else
        mv "$destination.new" "$destination"
    fi
}
patch_runtime_source src/graphics/command_processor.cpp command-processor-timing.patch command_processor.cpp
patch_runtime_source src/graphics/vulkan/command_processor.cpp vulkan-residency.patch vulkan_command_processor.cpp
patch_runtime_source src/graphics/vulkan/deferred_command_buffer.cpp vulkan-deferred-timing.patch deferred_command_buffer.cpp
patch_runtime_source include/rex/graphics/vulkan/deferred_command_buffer.h vulkan-deferred-interface.patch overlays/rex/graphics/vulkan/deferred_command_buffer.h
patch_runtime_source src/graphics/vulkan/render_target_cache.cpp vulkan-resolve-specialization.patch vulkan_render_target_cache.cpp
patch_runtime_source src/graphics/shared_memory.cpp shared-memory-read-hook.patch shared_memory.cpp
patch_runtime_source src/graphics/vulkan/shared_memory.cpp vulkan-shared-memory-hoist.patch vulkan_shared_memory.cpp
patch_runtime_source src/graphics/vulkan/pipeline_cache.cpp vulkan-pipeline-storage.patch vulkan_pipeline_cache.cpp
python3 "$root/tools/build_resolve_specialization.py" "$REXGLUE_SRC/src/graphics/shaders/vulkan_spirv" \
    "$build/title/cod3_resolve_shaders.h"
cmake -S "$template" -B "$build/title" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$PS5_PAYLOAD_SDK/toolchain/prospero.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DTITLE_GAME="$root/ps5" \
    -DPS5_VULKAN_DIR="$PS5_VULKAN_DIR"
cmake --build "$build/title" --target link --parallel "${COD3_JOBS:-4}"
package="$template/dist/PPSA90121"
cp "$root/ps5/cod3.toml" "$package/cod3.toml"
cp "$root/ps5/assets/launcher.png" "$package/launcher.png"
cp "$REXGLUE_SRC/thirdparty/imgui/misc/fonts/Roboto-Medium.ttf" "$package/launcher-font.ttf"
cp "$root/ps5/assets/Roboto-LICENSE.txt" "$package/licenses/Roboto-LICENSE.txt"
printf 'Package: %s\n' "$package"
