get_filename_component(COD3_ROOT "${TITLE_DIR}/.." ABSOLUTE)
set(TITLE_RESULTS_FILE /app0/cod3-startup.txt)
set(TITLE_ARGS --log_level=info)

rex_ps5_module(cod3_recomp GENERATED "${COD3_ROOT}/generated/default"
    INCLUDES "${COD3_ROOT}/src")
set(COD3_LEVELS blkbrn chambois credits crssrds falaise forest fuelplnt hostage
    island laison mace2 mayenne nightd saint_lo stbert)
foreach(level IN LISTS COD3_LEVELS)
    rex_ps5_module(cod3_${level}
        GENERATED "${COD3_ROOT}/generated/${level}"
        PREFIX cod3_${level}_)
endforeach()

add_library(cod3_app OBJECT "${COD3_ROOT}/src/main.cpp" "${COD3_ROOT}/src/script_fibers.cpp"
    "${COD3_ROOT}/src/title_patches.cpp" "${COD3_ROOT}/src/launcher.cpp"
    "${COD3_ROOT}/src/cod3_toast.cpp" "${COD3_ROOT}/src/cod3_sound.cpp"
    "${TITLE_DIR}/modules_static.cpp" "${REX_APP_SOURCE}")
target_include_directories(cod3_app PRIVATE "${COD3_ROOT}" "${COD3_ROOT}/src"
    "${CMAKE_SOURCE_DIR}/src"
    "${REXGLUE_SRC}/thirdparty/stb"
    "${REXGLUE_SRC}/thirdparty/vulkan-headers/include"
    "${REXGLUE_SRC}/thirdparty/vulkan-memory-allocator/include"
    "${REXGLUE_SRC}/thirdparty/glslang")
rex_ps5_settings(cod3_app)
rex_ps5_link_objects(cod3_app)

# Override the runtime archive's command processors for this title only.
add_library(cod3_command_processor OBJECT "${CMAKE_BINARY_DIR}/command_processor.cpp"
    "${CMAKE_BINARY_DIR}/vulkan_command_processor.cpp" "${CMAKE_BINARY_DIR}/deferred_command_buffer.cpp"
    "${CMAKE_BINARY_DIR}/vulkan_render_target_cache.cpp" "${CMAKE_BINARY_DIR}/shared_memory.cpp"
    "${CMAKE_BINARY_DIR}/vulkan_shared_memory.cpp" "${CMAKE_BINARY_DIR}/vulkan_pipeline_cache.cpp")
target_include_directories(cod3_command_processor PRIVATE
    "${CMAKE_BINARY_DIR}/overlays"
    "${REXGLUE_SRC}/src/graphics/vulkan"
    "${REXGLUE_SRC}/thirdparty/renderdoc"
    "${REXGLUE_SRC}/thirdparty/vulkan-headers/include"
    "${REXGLUE_SRC}/thirdparty/vulkan-memory-allocator/include"
    "${REXGLUE_SRC}/thirdparty/glslang")
rex_ps5_settings(cod3_command_processor)
target_compile_options(cod3_command_processor PRIVATE -O3 -ffp-model=strict -fno-char8_t)
rex_ps5_link_objects(cod3_command_processor)
