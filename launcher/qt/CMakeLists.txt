cmake_minimum_required(VERSION 3.21)
project(KirbyQtLauncher LANGUAGES CXX)
option(KIRBY_DEPLOY_QT "Install a relocatable Linux frontend and its Qt runtime" OFF)
if(KIRBY_DEPLOY_QT AND UNIX AND NOT APPLE)
    # Keep the executable directly inside qt-launcher on both platforms.
    set(CMAKE_INSTALL_BINDIR "." CACHE STRING "Launcher executable location")
    set(CMAKE_INSTALL_LIBDIR "lib" CACHE STRING "Private launcher libraries")
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
qt_add_executable(kirby-ui WIN32
    main.cpp
    app/window.cpp
    app/folder_view.cpp
    app/host_session.cpp
    app/translations.cpp
    pages/form.cpp
    pages/home.cpp
    pages/settings.cpp
    pages/install.cpp
    pages/controls.cpp
    pages/motion.cpp
    pages/saves.cpp
    pages/diagnostics.cpp
    theme/patchwork.cpp
    theme/form_controls.cpp
    theme/dialogs.cpp
    selftest/preview.cpp
)
target_include_directories(kirby-ui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(kirby-ui PRIVATE Qt6::Widgets)
target_compile_features(kirby-ui PRIVATE cxx_std_20)
set_target_properties(kirby-ui PROPERTIES AUTORCC ON)
if(APPLE)
    set_target_properties(kirby-ui PROPERTIES MACOSX_BUNDLE OFF)
endif()
target_sources(kirby-ui PRIVATE artwork.qrc)
if(KIRBY_DEPLOY_QT AND UNIX AND NOT APPLE)
    if(Qt6_VERSION VERSION_LESS 6.5)
        message(FATAL_ERROR "Linux runtime deployment needs Qt 6.5 or later")
    endif()
    set_target_properties(kirby-ui PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
    qt_import_plugins(kirby-ui INCLUDE Qt6::QOffscreenIntegrationPlugin Qt6::QXcbIntegrationPlugin)
    install(TARGETS kirby-ui RUNTIME DESTINATION ".")
    qt_generate_deploy_app_script(TARGET kirby-ui OUTPUT_SCRIPT deploy NO_TRANSLATIONS)
    install(SCRIPT "${deploy}")
    get_target_property(qmake Qt6::qmake IMPORTED_LOCATION)
    execute_process(COMMAND "${qmake}" -query QT_INSTALL_TRANSLATIONS
                    OUTPUT_VARIABLE qm_dir OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    install(FILES "${qm_dir}/qtbase_zh_CN.qm" "${qm_dir}/qtbase_es.qm" DESTINATION translations)
    install(FILES "../../LICENSE" "../../licenses/LICENSE-launcher-font.txt" DESTINATION licenses)
endif()
if(WIN32)
    enable_language(RC)
    # GNU windres splits -I paths containing spaces when invoking GCC. The icon
    # is relative to launcher.rc and needs none of the C++ or Qt include paths.
    add_library(kirby-ui-icon OBJECT ../launcher.rc)
    if(NOT MINGW)
        target_include_directories(kirby-ui-icon PRIVATE ..)
    endif()
    target_sources(kirby-ui PRIVATE $<TARGET_OBJECTS:kirby-ui-icon>)
    # Keep this kit's runtime separate from the game's LLVM-MinGW libraries.
    get_target_property(qmake Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(qt_bin "${qmake}" DIRECTORY)
    get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(notices "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/licenses")
    if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
        set(notices "${CMAKE_CURRENT_BINARY_DIR}/licenses")
    endif()
    file(MAKE_DIRECTORY "${notices}")
    configure_file("../../LICENSE" "${notices}/LICENSE-project.txt" COPYONLY)
    configure_file("../../licenses/LICENSE-launcher-font.txt" "${notices}/LICENSE-launcher-font.txt" COPYONLY)
    foreach(module qtbase qtsvg qttranslations)
        set(record "${qt_bin}/../sbom/${module}-${Qt6_VERSION}.spdx")
        if(EXISTS "${record}")
            file(COPY "${record}" DESTINATION "${notices}")
        endif()
    endforeach()
    foreach(component gcc mingw-w64 winpthreads)
        if(IS_DIRECTORY "${compiler_bin}/../licenses/${component}")
            file(COPY "${compiler_bin}/../licenses/${component}" DESTINATION "${notices}/compiler")
        endif()
    endforeach()
    add_custom_command(TARGET kirby-ui POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E env "PATH=${compiler_bin};${qt_bin};$ENV{PATH}"
        "${qt_bin}/windeployqt.exe" --release --no-opengl-sw --no-system-d3d-compiler
        --no-quick-import --include-plugins qoffscreen --translations zh_CN,es "$<TARGET_FILE:kirby-ui>" VERBATIM)
endif()
