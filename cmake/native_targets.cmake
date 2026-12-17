if(NOT DEFINED KIRBY_GENERATED_ROOT)
    set(KIRBY_GENERATED_ROOT "${KIRBY_PROJECT_ROOT}/generated")
endif()
if(WIN32 AND EXISTS "${DATA_INIT_BLOB_ASM}")
    include("${KIRBY_PROJECT_ROOT}/cmake/windows-data.cmake")
    kirby_use_windows_data_blob(mkw_game_data "${DATA_INIT_BLOB_ASM}")
endif()

# Bring-up requires Dawn validation even when translated code uses Release.
# Upstream disables validation and robustness in this translation unit with NDEBUG.
set_property(SOURCE "${MKW_AURORA_DIR}/lib/webgpu/gpu.cpp"
    TARGET_DIRECTORY aurora_core APPEND PROPERTY COMPILE_OPTIONS -UNDEBUG)

# Keep upstream's diagnostics, but give Kirby its own process entry point.
set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp" APPEND PROPERTY
    COMPILE_DEFINITIONS main=KirbyLegacyMain)
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/app/main.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/app/frame_log.cpp")
add_executable(kirby_frame_log_test "${KIRBY_PROJECT_ROOT}/tests/unit/frame_log_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/frame_log.cpp")
target_compile_features(kirby_frame_log_test PRIVATE cxx_std_20)
target_include_directories(kirby_frame_log_test PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/include")
add_test(NAME kirby_frame_log COMMAND kirby_frame_log_test)
add_executable(kirby_command_line_test "${KIRBY_PROJECT_ROOT}/tests/unit/command_line_test.cpp")
target_compile_features(kirby_command_line_test PRIVATE cxx_std_20)
target_include_directories(kirby_command_line_test PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/include")
add_test(NAME kirby_command_line COMMAND kirby_command_line_test)
if(WIN32)
    set(kirby_icon_dir "${KIRBY_PROJECT_ROOT}/runtime/assets/icon")
    set_property(TARGET WiiCompiled_icon PROPERTY SOURCES "${kirby_icon_dir}/WiiCompiled.rc")
    set_property(SOURCE "${kirby_icon_dir}/WiiCompiled.rc" APPEND PROPERTY OBJECT_DEPENDS "${kirby_icon_dir}/kirby.ico")
    target_link_libraries(WiiCompiled PRIVATE shell32 bcrypt)
    target_link_libraries(kirby_command_line_test PRIVATE shell32)
    # Kirby exposes master volume, not the upstream Mario Kart media-session
    # ducking feature. Keep that optional integration out of this build so it
    # does not require generated C++/WinRT SDK headers inside the toolchain.
    if(CMAKE_CROSSCOMPILING)
        set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/music_attenuation.cpp"
            APPEND PROPERTY COMPILE_DEFINITIONS MKW_DISABLE_EXTERNAL_MEDIA_MONITOR)
    endif()
endif()
add_library(kirby_pcm_trace STATIC "${KIRBY_PROJECT_ROOT}/runtime/src/audio/pcm_trace.cpp")
target_include_directories(kirby_pcm_trace PUBLIC "${KIRBY_PROJECT_ROOT}/runtime/src/audio")
target_compile_features(kirby_pcm_trace PUBLIC cxx_std_20)
target_compile_options(kirby_pcm_trace PRIVATE -Wall -Wextra -Werror)
target_link_libraries(WiiCompiled PRIVATE kirby_pcm_trace)
add_executable(kirby_pcm_trace_test "${KIRBY_PROJECT_ROOT}/tests/unit/audio/pcm_trace_test.cpp")
target_link_libraries(kirby_pcm_trace_test PRIVATE kirby_pcm_trace)
add_test(NAME kirby_pcm_trace COMMAND kirby_pcm_trace_test)
add_library(kirby_presentation_log STATIC "${KIRBY_PROJECT_ROOT}/runtime/src/app/presentation_log.cpp")
target_include_directories(kirby_presentation_log PUBLIC "${KIRBY_PROJECT_ROOT}/runtime/src/app")
target_compile_features(kirby_presentation_log PUBLIC cxx_std_20)
target_compile_options(kirby_presentation_log PRIVATE -Wall -Wextra -Werror)
add_executable(kirby_presentation_log_test "${KIRBY_PROJECT_ROOT}/tests/unit/app/presentation_log_test.cpp")
target_link_libraries(kirby_presentation_log_test PRIVATE kirby_presentation_log)
add_test(NAME kirby_presentation_log COMMAND kirby_presentation_log_test)
add_library(kirby_wayland_presentation STATIC "${KIRBY_PROJECT_ROOT}/runtime/src/app/wayland_presentation.cpp")
target_link_libraries(kirby_wayland_presentation PRIVATE kirby_presentation_log ${AURORA_SDL3_TARGET})
target_compile_features(kirby_wayland_presentation PUBLIC cxx_std_20)
target_compile_options(kirby_wayland_presentation PRIVATE -Wall -Wextra -Werror)
if(UNIX AND NOT APPLE)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(KIRBY_WAYLAND QUIET IMPORTED_TARGET wayland-client)
        pkg_get_variable(KIRBY_PROTOCOL_DIR wayland-protocols pkgdatadir)
        find_program(KIRBY_WAYLAND_SCANNER wayland-scanner)
        set(kirby_presentation_xml "${KIRBY_PROTOCOL_DIR}/stable/presentation-time/presentation-time.xml")
        if(KIRBY_WAYLAND_FOUND AND KIRBY_WAYLAND_SCANNER AND EXISTS "${kirby_presentation_xml}")
            set(kirby_protocol_dir "${CMAKE_CURRENT_BINARY_DIR}/kirby-protocols")
            file(MAKE_DIRECTORY "${kirby_protocol_dir}")
            add_custom_command(OUTPUT "${kirby_protocol_dir}/kirby-presentation-time.h"
                COMMAND "${KIRBY_WAYLAND_SCANNER}" client-header "${kirby_presentation_xml}" "${kirby_protocol_dir}/kirby-presentation-time.h"
                DEPENDS "${kirby_presentation_xml}" VERBATIM)
            add_custom_command(OUTPUT "${kirby_protocol_dir}/kirby-presentation-time.c"
                COMMAND "${KIRBY_WAYLAND_SCANNER}" private-code "${kirby_presentation_xml}" "${kirby_protocol_dir}/kirby-presentation-time.c"
                DEPENDS "${kirby_presentation_xml}" VERBATIM)
            target_sources(kirby_wayland_presentation PRIVATE
                "${kirby_protocol_dir}/kirby-presentation-time.h" "${kirby_protocol_dir}/kirby-presentation-time.c")
            target_include_directories(kirby_wayland_presentation PRIVATE "${kirby_protocol_dir}")
            target_compile_definitions(kirby_wayland_presentation PRIVATE KIRBY_HAVE_WAYLAND_PRESENTATION=1)
            target_link_libraries(kirby_wayland_presentation PRIVATE PkgConfig::KIRBY_WAYLAND)
        endif()
    endif()
endif()
target_link_libraries(WiiCompiled PRIVATE kirby_wayland_presentation kirby_presentation_log)
add_executable(kirby_wayland_protocol_probe "${KIRBY_PROJECT_ROOT}/tests/integration/wayland_protocol_probe.cpp")
target_link_libraries(kirby_wayland_protocol_probe PRIVATE kirby_wayland_presentation kirby_presentation_log ${AURORA_SDL3_TARGET})
target_compile_features(kirby_wayland_protocol_probe PRIVATE cxx_std_20)
target_compile_definitions(kirby_wayland_protocol_probe PRIVATE SDL_MAIN_HANDLED)
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/cache.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/native-src/graphics/cache.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/devices/ax.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/native-src/devices/dsp.cpp"
    "${KIRBY_PROJECT_ROOT}/tests/integration/ax_probe.cpp"
    "${KIRBY_GENERATED_ROOT}/functions/func_80684770.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/boot/boot_memory.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/boot/clock.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/devices/interrupts.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/devices/video_si.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/devices/ipl.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/services/ios_service.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/native-src/services/ios.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/native-src/threading/scheduler.cpp")
configure_file("${KIRBY_PROJECT_ROOT}/runtime/include/kirby/devices/ipl.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/kirby_ipl.h" COPYONLY)
configure_file("${KIRBY_PROJECT_ROOT}/runtime/include/kirby/devices/interrupts.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/kirby_interrupts.h" COPYONLY)
add_executable(kirby_interrupts_test "${KIRBY_PROJECT_ROOT}/tests/unit/devices/interrupts_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/interrupts.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/video_si.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/ipl.cpp")
target_compile_features(kirby_interrupts_test PRIVATE cxx_std_20)
target_compile_options(kirby_interrupts_test PRIVATE -Wall -Wextra -Werror)
enable_testing()
add_test(NAME kirby_interrupts COMMAND kirby_interrupts_test)
add_executable(kirby_flat_mmio_test "${KIRBY_PROJECT_ROOT}/tests/unit/boot/flat_mmio_test.cpp")
target_include_directories(kirby_flat_mmio_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(kirby_flat_mmio_test PRIVATE cxx_std_20)
target_compile_options(kirby_flat_mmio_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_flat_mmio COMMAND kirby_flat_mmio_test)
add_executable(kirby_video_si_test "${KIRBY_PROJECT_ROOT}/tests/unit/devices/video_si_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/video_si.cpp")
target_compile_features(kirby_video_si_test PRIVATE cxx_std_20)
target_compile_options(kirby_video_si_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_video_si COMMAND kirby_video_si_test)
add_executable(kirby_ipl_test "${KIRBY_PROJECT_ROOT}/tests/unit/devices/ipl_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/ipl.cpp")
target_compile_features(kirby_ipl_test PRIVATE cxx_std_20)
target_compile_options(kirby_ipl_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_ipl COMMAND kirby_ipl_test)
add_executable(kirby_exi_dma_test "${KIRBY_PROJECT_ROOT}/tests/unit/devices/exi_dma_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/interrupts.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/video_si.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/ipl.cpp")
target_compile_features(kirby_exi_dma_test PRIVATE cxx_std_20)
target_compile_options(kirby_exi_dma_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_exi_dma COMMAND kirby_exi_dma_test)
add_executable(kirby_boot_memory_test "${KIRBY_PROJECT_ROOT}/tests/unit/boot/boot_memory_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/boot/boot_memory.cpp")
target_compile_features(kirby_boot_memory_test PRIVATE cxx_std_20)
target_compile_options(kirby_boot_memory_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_boot_memory COMMAND kirby_boot_memory_test)
foreach(target kirby_interrupts_test kirby_exi_dma_test)
    target_sources(${target} PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/boot/clock.cpp")
endforeach()
add_executable(kirby_clock_test "${KIRBY_PROJECT_ROOT}/tests/unit/boot/clock_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/boot/clock.cpp")
target_compile_features(kirby_clock_test PRIVATE cxx_std_20)
target_compile_options(kirby_clock_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_clock COMMAND kirby_clock_test)

configure_file("${KIRBY_PROJECT_ROOT}/runtime/include/kirby/devices/dsp.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/kirby_dsp.h" COPYONLY)
foreach(target WiiCompiled kirby_interrupts_test kirby_exi_dma_test)
    target_sources(${target} PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/devices/dsp.cpp")
endforeach()
add_executable(kirby_dsp_boot_test "${KIRBY_PROJECT_ROOT}/tests/unit/devices/dsp_boot_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/dsp.cpp")
target_compile_features(kirby_dsp_boot_test PRIVATE cxx_std_20)
target_compile_options(kirby_dsp_boot_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_dsp_boot COMMAND kirby_dsp_boot_test)
add_executable(kirby_audio_dma_test "${KIRBY_PROJECT_ROOT}/tests/unit/devices/audio_dma_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/audio_dma.cpp")
target_compile_features(kirby_audio_dma_test PRIVATE cxx_std_20)
target_compile_options(kirby_audio_dma_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_audio_dma COMMAND kirby_audio_dma_test)
foreach(target WiiCompiled kirby_dsp_boot_test kirby_interrupts_test kirby_exi_dma_test)
    target_sources(${target} PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/devices/audio_dma.cpp")
endforeach()
add_executable(kirby_ios_service_test "${KIRBY_PROJECT_ROOT}/tests/unit/services/ios_service_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/ios_service.cpp")
target_compile_features(kirby_ios_service_test PRIVATE cxx_std_20)
target_compile_options(kirby_ios_service_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_ios_service COMMAND kirby_ios_service_test)
foreach(target WiiCompiled kirby_ios_service_test)
    target_sources(${target} PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/services/nand.cpp")
endforeach()
add_executable(kirby_nand_test "${KIRBY_PROJECT_ROOT}/tests/unit/services/nand_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/nand.cpp")
target_compile_features(kirby_nand_test PRIVATE cxx_std_20)
target_compile_options(kirby_nand_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_nand COMMAND kirby_nand_test)
add_executable(kirby_ios_nand_test "${KIRBY_PROJECT_ROOT}/tests/unit/services/ios_nand_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/ios_service.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/nand.cpp")
target_compile_features(kirby_ios_nand_test PRIVATE cxx_std_20)
target_compile_options(kirby_ios_nand_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_ios_nand COMMAND kirby_ios_nand_test)
foreach(target WiiCompiled kirby_ios_service_test kirby_ios_nand_test)
    target_sources(${target} PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/services/disc.cpp")
endforeach()
add_executable(kirby_disc_test "${KIRBY_PROJECT_ROOT}/tests/unit/services/disc_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/disc.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/ios_service.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/nand.cpp")
target_compile_features(kirby_disc_test PRIVATE cxx_std_20)
target_compile_options(kirby_disc_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_disc COMMAND kirby_disc_test)
foreach(target WiiCompiled kirby_ios_service_test kirby_ios_nand_test kirby_disc_test)
    target_sources(${target} PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/services/es_metadata.cpp")
endforeach()
add_executable(kirby_es_metadata_test "${KIRBY_PROJECT_ROOT}/tests/unit/services/es_metadata_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/es_metadata.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/ios_service.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/disc.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/services/nand.cpp")
target_compile_features(kirby_es_metadata_test PRIVATE cxx_std_20)
target_compile_options(kirby_es_metadata_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_es_metadata COMMAND kirby_es_metadata_test)
add_executable(kirby_ave_gpio_test "${KIRBY_PROJECT_ROOT}/tests/unit/devices/ave_gpio_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/devices/video_si.cpp")
target_compile_features(kirby_ave_gpio_test PRIVATE cxx_std_20)
target_compile_options(kirby_ave_gpio_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_ave_gpio COMMAND kirby_ave_gpio_test)

# Keep every generated gather write on Kirby's CP/PI transport. The upstream
# implementations contain Mario Kart-specific GXData/display-list addresses.
foreach(source gx_fifo.cpp gx_stubs.cpp)
    foreach(suffix Write8 Write16 Write32 WriteFloat WriteBurst)
        set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/hle/gx/${source}" APPEND PROPERTY
            COMPILE_DEFINITIONS "GX_HLE_FIFO_${suffix}=KirbyUnusedUpstreamFifo_${suffix}")
    endforeach()
endforeach()
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_bridge.cpp")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/pos_matrix.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/native-src/graphics/matrix.cpp"
    "${KIRBY_PROJECT_ROOT}/tests/integration/pos_matrix_probe.cpp"
    "${KIRBY_GENERATED_ROOT}/functions/func_8068BD70.cpp")
set_source_files_properties("${KIRBY_GENERATED_ROOT}/functions/func_8068BD70.cpp" PROPERTIES
    SKIP_PRECOMPILE_HEADERS ON COMPILE_OPTIONS "-O2;-fno-fast-math;-ffp-contract=off;-fno-slp-vectorize")
foreach(target WiiCompiled kirby_interrupts_test kirby_exi_dma_test)
    target_sources(${target} PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_fifo.cpp")
endforeach()
add_executable(kirby_gx_fifo_test "${KIRBY_PROJECT_ROOT}/tests/unit/graphics/gx_fifo_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_fifo.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_bridge.cpp")
target_compile_features(kirby_gx_fifo_test PRIVATE cxx_std_20)
target_compile_options(kirby_gx_fifo_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_gx_fifo COMMAND kirby_gx_fifo_test)

configure_file("${KIRBY_PROJECT_ROOT}/runtime/include/kirby/graphics/gx_fifo.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/kirby_gx_fifo.h" COPYONLY)

add_library(kirby_gx_renderer OBJECT "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_renderer.cpp")
target_sources(kirby_gx_renderer PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_xfb.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/xfb.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_draw.cpp")
target_include_directories(kirby_gx_renderer PRIVATE "${MKW_AURORA_DIR}/lib")
target_link_libraries(kirby_gx_renderer PRIVATE aurora::gx absl::flat_hash_map Tracy::TracyClient)
target_compile_features(kirby_gx_renderer PRIVATE cxx_std_20)
target_compile_options(kirby_gx_renderer PRIVATE -g)
target_compile_definitions(kirby_gx_renderer PRIVATE TARGET_PC SDL_MAIN_HANDLED)
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_stream.cpp"
    $<TARGET_OBJECTS:kirby_gx_renderer>)
add_executable(kirby_gx_stream_test "${KIRBY_PROJECT_ROOT}/tests/unit/graphics/gx_stream_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_stream.cpp")
target_compile_features(kirby_gx_stream_test PRIVATE cxx_std_20)
target_compile_options(kirby_gx_stream_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_gx_stream COMMAND kirby_gx_stream_test)
add_executable(kirby_gx_renderer_test "${KIRBY_PROJECT_ROOT}/tests/unit/graphics/gx_renderer_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_fifo.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/gx_stream.cpp")
if(APPLE)
    # Apple's linker already rescans archives and has no GNU RESCAN group.
    target_link_libraries(kirby_gx_renderer_test PRIVATE kirby_gx_renderer
        aurora::gx aurora::vi aurora::core absl::flat_hash_map Tracy::TracyClient)
else()
    target_link_libraries(kirby_gx_renderer_test PRIVATE kirby_gx_renderer
        "$<LINK_GROUP:RESCAN,aurora::gx,aurora::vi,aurora::core>" absl::flat_hash_map Tracy::TracyClient)
endif()
target_include_directories(kirby_gx_renderer_test PRIVATE "${MKW_AURORA_DIR}/lib")
target_compile_features(kirby_gx_renderer_test PRIVATE cxx_std_20)
add_test(NAME kirby_gx_renderer COMMAND kirby_gx_renderer_test)
if(APPLE)
    add_executable(kirby_readback_wait_test "${KIRBY_PROJECT_ROOT}/tests/unit/graphics/readback_wait_test.cpp")
    target_include_directories(kirby_readback_wait_test PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/graphics")
    target_compile_features(kirby_readback_wait_test PRIVATE cxx_std_20)
    add_test(NAME kirby_readback_wait COMMAND kirby_readback_wait_test)
endif()
add_executable(kirby_xfb_test "${KIRBY_PROJECT_ROOT}/tests/unit/graphics/xfb_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/xfb.cpp")
target_compile_features(kirby_xfb_test PRIVATE cxx_std_20)
target_compile_options(kirby_xfb_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_xfb COMMAND kirby_xfb_test)

# WPAD uses Aurora's native input backend; guest reports/callbacks stay in Kirby's bridge.
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/native-src/input/wpad.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/input/controller_mapping.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/input/controller_motion.cpp")
include("${KIRBY_PROJECT_ROOT}/cmake/button_icons.cmake")
target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/button_prompts.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/button_prompt_art.cpp")
target_include_directories(WiiCompiled PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/kirby-generated")
target_link_libraries(WiiCompiled PRIVATE aurora::wpad absl::flat_hash_map)

target_sources(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/threading/continuations.cpp"
    "${KIRBY_PROJECT_ROOT}/tests/integration/thread_probe.cpp"
    "${KIRBY_PROJECT_ROOT}/tests/integration/controller_probe.cpp")
target_include_directories(WiiCompiled PRIVATE "${MKW_AURORA_DIR}/lib")

add_executable(kirby_cache_test "${KIRBY_PROJECT_ROOT}/tests/unit/graphics/cache_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/graphics/cache.cpp")
foreach(address 80663A80 80663AB0 80663AE0 80663B10 80663B40)
    target_sources(kirby_cache_test PRIVATE "${KIRBY_GENERATED_ROOT}/functions/func_${address}.cpp")
endforeach()
target_include_directories(kirby_cache_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(kirby_cache_test PRIVATE cxx_std_20)
add_test(NAME kirby_cache COMMAND kirby_cache_test)

include("${KIRBY_PROJECT_ROOT}/cmake/dawn-profile.cmake")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(kirby_build_info_header "${CMAKE_CURRENT_BINARY_DIR}/kirby-generated/KirbyBuildInfo.h")
string(TOUPPER "${CMAKE_BUILD_TYPE}" kirby_build_configuration)
add_custom_target(kirby_build_record
    COMMAND "${Python3_EXECUTABLE}" "${KIRBY_PROJECT_ROOT}/tools/build_info.py"
        --source "${KIRBY_PROJECT_ROOT}" --output "${kirby_build_info_header}"
        "--compiler=${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
        "--build-type=${CMAKE_BUILD_TYPE}"
        "--compiler-options=${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${kirby_build_configuration}}${kirby_profile_compiler_options}"
    BYPRODUCTS "${kirby_build_info_header}" VERBATIM)
add_library(kirby_build_info STATIC "${KIRBY_PROJECT_ROOT}/runtime/src/app/build_info.cpp")
add_dependencies(kirby_build_info kirby_build_record)
target_include_directories(kirby_build_info PUBLIC "${KIRBY_PROJECT_ROOT}/runtime/include"
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/kirby-generated")
target_link_libraries(kirby_build_info PRIVATE mkw::toml11)
target_compile_features(kirby_build_info PUBLIC cxx_std_20)
target_compile_options(kirby_build_info PRIVATE -Wall -Wextra -Werror)
target_link_libraries(WiiCompiled PRIVATE kirby_build_info)
add_executable(kirby_build_info_test "${KIRBY_PROJECT_ROOT}/tests/unit/build_info_test.cpp")
target_link_libraries(kirby_build_info_test PRIVATE kirby_build_info)
add_test(NAME kirby_build_info COMMAND kirby_build_info_test)
add_executable(kirby_build_probe_test "${KIRBY_PROJECT_ROOT}/tests/unit/build_probe_test.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/build_probe.cpp")
target_include_directories(kirby_build_probe_test PRIVATE "${KIRBY_PROJECT_ROOT}/launcher")
target_link_libraries(kirby_build_probe_test PRIVATE kirby_build_info ${AURORA_SDL3_TARGET})
add_test(NAME kirby_build_probe COMMAND kirby_build_probe_test)
set_tests_properties(kirby_build_probe PROPERTIES TIMEOUT 10)

if(NOT EXISTS "${KIRBY_PROJECT_ROOT}/vendor/json/single_include/nlohmann/json.hpp")
    message(FATAL_ERROR "Pinned JSON headers are missing; run python3 tools/bootstrap.py")
endif()
add_library(kirby_setup STATIC "${KIRBY_PROJECT_ROOT}/launcher/setup/protocol.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/setup/job.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/setup/installation.cpp")
target_link_libraries(kirby_setup PRIVATE mkw::cryptopp)
target_include_directories(kirby_setup PUBLIC "${KIRBY_PROJECT_ROOT}/launcher"
    PRIVATE "${KIRBY_PROJECT_ROOT}/vendor/json/single_include")
target_compile_features(kirby_setup PUBLIC cxx_std_20)
target_compile_options(kirby_setup PRIVATE -Wall -Wextra -Werror)
add_executable(kirby_setup_protocol_test "${KIRBY_PROJECT_ROOT}/tests/unit/setup_protocol_test.cpp")
target_include_directories(kirby_setup_protocol_test PRIVATE "${KIRBY_PROJECT_ROOT}/vendor/json/single_include")
target_link_libraries(kirby_setup_protocol_test PRIVATE kirby_setup)
add_test(NAME kirby_setup_protocol COMMAND kirby_setup_protocol_test)
add_executable(kirby_setup_job_test "${KIRBY_PROJECT_ROOT}/tests/unit/setup_job_test.cpp")
target_include_directories(kirby_setup_job_test PRIVATE "${KIRBY_PROJECT_ROOT}/vendor/json/single_include")
target_link_libraries(kirby_setup_job_test PRIVATE kirby_setup)
add_test(NAME kirby_setup_job COMMAND kirby_setup_job_test)
set_tests_properties(kirby_setup_job PROPERTIES TIMEOUT 15)
add_executable(kirby_setup_install_protocol_test "${KIRBY_PROJECT_ROOT}/tests/unit/setup_install_protocol_test.cpp")
target_include_directories(kirby_setup_install_protocol_test PRIVATE "${KIRBY_PROJECT_ROOT}/vendor/json/single_include")
target_link_libraries(kirby_setup_install_protocol_test PRIVATE kirby_setup)
add_test(NAME kirby_setup_install_protocol COMMAND kirby_setup_install_protocol_test)
add_executable(kirby_setup_installation_test "${KIRBY_PROJECT_ROOT}/tests/unit/setup_installation_test.cpp")
target_include_directories(kirby_setup_installation_test PRIVATE "${KIRBY_PROJECT_ROOT}/vendor/json/single_include")
target_link_libraries(kirby_setup_installation_test PRIVATE kirby_setup)
if(WIN32)
    target_link_libraries(kirby_setup_installation_test PRIVATE shell32)
endif()
add_test(NAME kirby_setup_installation COMMAND kirby_setup_installation_test)

add_library(kirby_settings STATIC "${KIRBY_PROJECT_ROOT}/runtime/src/app/settings.cpp")
target_sources(kirby_settings PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/input/bindings.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/input/binding_capture.cpp")
target_sources(WiiCompiled PRIVATE
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/settings_overlay.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/input.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/layout.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/style.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/basic_page.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/translations.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/language.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/graphics_page.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/bindings_page.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/motion_page.cpp")
add_library(kirby_osd_motion STATIC
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/motion_settings.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/motion_session.cpp")
target_include_directories(kirby_osd_motion PUBLIC "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd")
target_link_libraries(kirby_osd_motion PUBLIC kirby_settings ${AURORA_SDL3_TARGET})
target_compile_features(kirby_osd_motion PUBLIC cxx_std_20)
target_compile_options(kirby_osd_motion PRIVATE -Wall -Wextra -Werror)
target_link_libraries(WiiCompiled PRIVATE kirby_osd_motion)
add_executable(kirby_osd_motion_test "${KIRBY_PROJECT_ROOT}/tests/unit/osd_motion_test.cpp")
target_link_libraries(kirby_osd_motion_test PRIVATE kirby_osd_motion)
add_test(NAME kirby_osd_motion COMMAND kirby_osd_motion_test)
add_executable(kirby_osd_i18n_test
    "${KIRBY_PROJECT_ROOT}/tests/unit/osd_i18n_test.cpp"
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd/translations.cpp")
target_include_directories(kirby_osd_i18n_test PRIVATE
    "${KIRBY_PROJECT_ROOT}/runtime/src/app/osd" "${KIRBY_PROJECT_ROOT}/launcher")
target_compile_features(kirby_osd_i18n_test PRIVATE cxx_std_20)
target_compile_options(kirby_osd_i18n_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME kirby_osd_i18n COMMAND kirby_osd_i18n_test)
add_test(NAME kirby_osd_i18n_catalog
    COMMAND "${Python3_EXECUTABLE}" -X utf8 "${KIRBY_PROJECT_ROOT}/tests/unit/test_osd_i18n.py")
target_include_directories(WiiCompiled PRIVATE "${KIRBY_PROJECT_ROOT}/launcher")
target_sources(kirby_settings PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/src/input/motion_device.cpp")
target_include_directories(kirby_settings PUBLIC "${KIRBY_PROJECT_ROOT}/runtime/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include" "${MKW_AURORA_DIR}/include")
target_link_libraries(kirby_settings PRIVATE mkw::toml11 ${AURORA_SDL3_TARGET})
target_compile_features(kirby_settings PUBLIC cxx_std_20)
target_compile_definitions(kirby_settings PRIVATE TARGET_PC=1)
target_compile_options(kirby_settings PRIVATE -Wall -Wextra -Werror)
target_link_libraries(WiiCompiled PRIVATE kirby_settings)
add_executable(kirby_settings_test "${KIRBY_PROJECT_ROOT}/tests/unit/settings_test.cpp")
target_link_libraries(kirby_settings_test PRIVATE kirby_settings)
add_test(NAME kirby_settings COMMAND kirby_settings_test)
add_executable(kirby_bindings_test "${KIRBY_PROJECT_ROOT}/tests/unit/bindings_test.cpp")
target_link_libraries(kirby_bindings_test PRIVATE kirby_settings)
add_test(NAME kirby_bindings COMMAND kirby_bindings_test)
add_executable(kirby_motion_test "${KIRBY_PROJECT_ROOT}/tests/unit/motion_test.cpp")
target_include_directories(kirby_motion_test PRIVATE "${KIRBY_PROJECT_ROOT}/launcher")
target_link_libraries(kirby_motion_test PRIVATE kirby_settings ${AURORA_SDL3_TARGET})
add_test(NAME kirby_motion COMMAND kirby_motion_test)
add_executable(kirby_binding_capture_test "${KIRBY_PROJECT_ROOT}/tests/unit/binding_capture_test.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/binding_capture.cpp")
target_include_directories(kirby_binding_capture_test PRIVATE "${KIRBY_PROJECT_ROOT}/launcher")
target_link_libraries(kirby_binding_capture_test PRIVATE kirby_settings ${AURORA_SDL3_TARGET})
add_test(NAME kirby_binding_capture COMMAND kirby_binding_capture_test)

add_executable(kirby_save_manager_test "${KIRBY_PROJECT_ROOT}/tests/unit/save_manager_test.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/save_manager.cpp")
target_include_directories(kirby_save_manager_test PRIVATE "${KIRBY_PROJECT_ROOT}/launcher")
target_compile_features(kirby_save_manager_test PRIVATE cxx_std_20)
target_link_libraries(kirby_save_manager_test PRIVATE mkw::cryptopp)
add_test(NAME kirby_save_manager COMMAND kirby_save_manager_test)

# Only owned targets and the patched upstream runtime need these headers.
# Generated translation targets keep their existing include paths.
get_property(kirby_build_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(kirby_test_targets)
foreach(target IN LISTS kirby_build_targets)
    get_target_property(kirby_target_type ${target} TYPE)
    if(target MATCHES "^kirby_.*_test$")
        list(APPEND kirby_test_targets ${target})
    endif()
    if(NOT kirby_target_type STREQUAL "UTILITY" AND
       (target MATCHES "^kirby_" OR target STREQUAL "WiiCompiled" OR target STREQUAL "mkw_runtime_common"))
        target_include_directories(${target} PRIVATE "${KIRBY_PROJECT_ROOT}/runtime/include")
    endif()
endforeach()

add_custom_target(kirby_tests DEPENDS ${kirby_test_targets})

add_executable(kirby-launcher "${KIRBY_PROJECT_ROOT}/launcher/main.cpp")
target_sources(kirby-launcher PRIVATE
    "${KIRBY_PROJECT_ROOT}/launcher/desktop_service.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/language.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/build_probe.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/binding_capture.cpp"
    "${KIRBY_PROJECT_ROOT}/launcher/save_manager.cpp")
target_include_directories(kirby-launcher PRIVATE "${KIRBY_PROJECT_ROOT}/launcher" "${KIRBY_PROJECT_ROOT}/vendor/json/single_include")
target_compile_features(kirby-launcher PRIVATE cxx_std_20)
target_compile_definitions(kirby-launcher PRIVATE SDL_MAIN_HANDLED)
target_link_libraries(kirby-launcher PRIVATE ${AURORA_SDL3_TARGET} kirby_settings kirby_build_info kirby_setup mkw::cryptopp)
if(NOT APPLE)
    set_target_properties(kirby-launcher PROPERTIES BUILD_RPATH "\$ORIGIN/../../local/host-libs")
endif()
if(WIN32)
    target_sources(kirby-launcher PRIVATE "${KIRBY_PROJECT_ROOT}/launcher/launcher.rc")
    target_link_libraries(kirby-launcher PRIVATE shell32 bcrypt)
    aurora_copy_runtime_dlls(kirby-launcher)
endif()
include("${KIRBY_PROJECT_ROOT}/cmake/qt_launcher.cmake")
