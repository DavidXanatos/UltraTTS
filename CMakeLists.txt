cmake_minimum_required(VERSION 3.21)

# The version is written down once, in version.h, for all platforms.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/version.h" UTTS_VERSION_LINES
    REGEX "^#define[ \t]+VERSION_(MJR|MIN|REV)[ \t]+[0-9]+")
foreach(part MJR MIN REV)
    string(REGEX MATCH "VERSION_${part}[ \t]+([0-9]+)" _ "${UTTS_VERSION_LINES}")
    set(UTTS_VERSION_${part} "${CMAKE_MATCH_1}")
endforeach()
if(UTTS_VERSION_MJR STREQUAL "" OR UTTS_VERSION_MIN STREQUAL "" OR UTTS_VERSION_REV STREQUAL "")
    message(FATAL_ERROR "could not read the version from version.h")
endif()

project(UltraTTS
    VERSION ${UTTS_VERSION_MJR}.${UTTS_VERSION_MIN}.${UTTS_VERSION_REV}
    DESCRIPTION "UltraTTS - a text to speech reader"
    LANGUAGES C CXX
)

#
# This is the Linux build. Windows uses UltraTTS.sln, which has two builds: x86
# with Qt 5, where the speech comes from SAPI 4 and 5, and x64 with Qt 6, where
# it comes from Piper as it does here - a neural TTS that runs offline, with
# voices that are downloaded from within the application.
#
# Nothing is downloaded while building: everything besides Qt is in 3rdparty/.
#
# The result is one self-contained directory, Bin/linux-<arch>, that can be
# copied anywhere: the application, its libraries in lib/, and - once
# downloaded - the voices in voices/. See Linux/README.md.
#
if(NOT UNIX OR APPLE)
    message(FATAL_ERROR "This CMake build is for Linux; on Windows use UltraTTS.sln.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# A Debug build (an IDE's default) gets a directory of its own, so it never overwrites
# the Release build - the one that ships - as Visual Studio keeps x64\Debug apart.
set(UTTS_OUTPUT_DIR "${CMAKE_SOURCE_DIR}/Bin/linux-${CMAKE_SYSTEM_PROCESSOR}")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    string(APPEND UTTS_OUTPUT_DIR "-debug")
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${UTTS_OUTPUT_DIR}")

#
# The executable finds its libraries relative to itself, so the directory works
# from wherever it is unpacked, with no wrapper script and no LD_LIBRARY_PATH.
#
# --disable-new-dtags asks for DT_RPATH instead of DT_RUNPATH. The difference
# matters: DT_RUNPATH applies only to the object carrying it, DT_RPATH also to
# everything that object pulls in - and some bundled libraries depend on other
# bundled libraries without a search path of their own (libxcb-image on
# libxcb-util, for one). With DT_RUNPATH those would quietly come from the
# system, and the bundle would turn out incomplete on a machine lacking them.
#
option(UTTS_BUNDLE "Bundle Qt and the other runtime libraries into the output directory" ON)

set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
set(CMAKE_INSTALL_RPATH "$ORIGIN/lib")
add_link_options(-Wl,--disable-new-dtags -Wl,--as-needed)

# Locate the Qt that is installed, so neither an IDE nor a plain `cmake -S . -B build`
# needs -DCMAKE_PREFIX_PATH: the user's Qt installer folder (~/Qt/6.x/gcc_64, which
# carries the private headers), then /opt/Qt. An explicit CMAKE_PREFIX_PATH / Qt6_DIR
# (CI, packagers) is never overridden; without any of them the system Qt is used.
if(NOT DEFINED CMAKE_PREFIX_PATH AND NOT DEFINED ENV{CMAKE_PREFIX_PATH} AND NOT DEFINED Qt6_DIR)
    file(GLOB _qt_candidates "$ENV{HOME}/Qt/6.*/gcc_64" "$ENV{HOME}/Qt/6.*/gcc_arm64")
    if(NOT _qt_candidates)
        file(GLOB _qt_candidates "/opt/Qt/6.*/gcc_64" "/opt/Qt/6.*/gcc_arm64")
    endif()
    if(_qt_candidates)
        list(SORT _qt_candidates COMPARE NATURAL ORDER DESCENDING)
        list(GET _qt_candidates 0 _qt_dir)
        message(STATUS "Using Qt found at ${_qt_dir}")
        set(CMAKE_PREFIX_PATH "${_qt_dir}")
    endif()
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network)
# Printing is optional: Qt's PrintSupport package refuses to load without the
# CUPS headers, and that is no reason not to build a text to speech reader.
find_package(Qt6 6.5 QUIET COMPONENTS PrintSupport)

include(cmake/ThirdParty.cmake)

# ---- the application ---------------------------------------------------------

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

add_executable(UltraTTS
    UltraTTS/main.cpp
    UltraTTS/UltraTTS.cpp
    UltraTTS/UltraTTS.h
    UltraTTS/UltraTTS.ui
    UltraTTS/UltraTTS.qrc
    UltraTTS/OptionsDlg.cpp
    UltraTTS/OptionsDlg.h
    UltraTTS/Options.ui
    UltraTTS/Ocr/Ocr.cpp
    UltraTTS/Ocr/Ocr.h
    UltraTTS/Ocr/OcrEngines.h
    UltraTTS/Ocr/OcrTess.cpp
    UltraTTS/Ocr/OcrLangDlg.cpp
    UltraTTS/Ocr/OcrLangDlg.h
    UltraTTS/Ocr/ScreenGrab.cpp
    UltraTTS/Ocr/ScreenGrab.h
    UltraTTS/Sapi/TTS.cpp
    UltraTTS/Sapi/TTS.h
    UltraTTS/Utils/Functions.cpp
    UltraTTS/Utils/Functions.h
    UltraTTS/Utils/LangDetect.cpp
    UltraTTS/Utils/LangDetect.h
    UltraTTS/Piper/TTSPiper.cpp
    UltraTTS/Piper/TTSPiper.h
    UltraTTS/Piper/PiperSynth.cpp
    UltraTTS/Piper/PiperSynth.h
    UltraTTS/Piper/AudioPlayer.cpp
    UltraTTS/Piper/AudioPlayer.h
    UltraTTS/Piper/VoiceManagerDlg.cpp
    UltraTTS/Piper/VoiceManagerDlg.h
    UltraTTS/Piper/RemoteControl.cpp
    UltraTTS/Piper/RemoteControl.h
    UGlobalHotkey/uglobalhotkeys.cpp
    UGlobalHotkey/uglobalhotkeys.h
    UGlobalHotkey/ukeysequence.cpp
    UGlobalHotkey/ukeysequence.h
    UGlobalHotkey/uexception.cpp
    UGlobalHotkey/uexception.h
)

#
# The sources were written for Visual Studio's forced include of stdafx.h, and
# rely on it for most of what they use. A precompiled header is the same thing.
# The engine files are kept out of it: they are plain C++ and include Piper's
# headers, which are better off not meeting Qt's keyword macros.
#
target_precompile_headers(UltraTTS PRIVATE UltraTTS/stdafx.h)
set_source_files_properties(
    UltraTTS/Piper/PiperSynth.cpp
    UltraTTS/Piper/AudioPlayer.cpp
    UltraTTS/Ocr/OcrTess.cpp
    PROPERTIES SKIP_PRECOMPILE_HEADERS ON SKIP_AUTOMOC ON)

target_include_directories(UltraTTS PRIVATE UltraTTS UGlobalHotkey)
target_compile_definitions(UltraTTS PRIVATE
    USE_PIPER
    USE_TESSERACT
    UGLOBALHOTKEY_NOEXPORT)

target_link_libraries(UltraTTS PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network
    utts_piper utts_audio utts_cld utts_tesseract)

#
# Under Wayland an application may not look at the screen; the picture for the
# screen OCR is asked from the desktop's screenshot portal instead, over D-Bus.
# Qt's own platform plugins use QtDBus, so it is in the bundle either way.
#
find_package(Qt6 6.5 QUIET COMPONENTS DBus)
if(Qt6DBus_FOUND)
    target_link_libraries(UltraTTS PRIVATE Qt6::DBus)
    target_compile_definitions(UltraTTS PRIVATE UTTS_PORTAL)
else()
    message(STATUS "Qt DBus not available - no screen OCR under Wayland")
endif()

if(Qt6PrintSupport_FOUND)
    target_link_libraries(UltraTTS PRIVATE Qt6::PrintSupport)
else()
    message(STATUS "Qt PrintSupport not available - building without printing")
endif()

#
# Global hotkeys and the Ctrl+C that fetches the selected text are X11 features.
# Only libxcb itself is linked - it is part of every X11 installation and Qt's
# own xcb plugin needs it anyway. XTest, used for the Ctrl+C, is loaded at run
# time if present.
#
find_library(UTTS_XCB_LIB xcb)
find_path(UTTS_XCB_INC xcb/xcb.h)
if(UTTS_XCB_LIB AND UTTS_XCB_INC)
    target_include_directories(UltraTTS PRIVATE "${UTTS_XCB_INC}")
    target_link_libraries(UltraTTS PRIVATE "${UTTS_XCB_LIB}")
else()
    message(WARNING "libxcb development files not found - building without global hotkeys")
    target_compile_definitions(UltraTTS PRIVATE UGLOBALHOTKEY_NO_X11)
endif()

# ---- run-time files next to the executable ------------------------------------

get_filename_component(UTTS_QT_PREFIX "${Qt6_DIR}/../../.." ABSOLUTE)

# The program's own description and icon, inside the file (cmake/AppInfo.cmake);
# before the bundling below, which works on the finished program.
include(cmake/AppInfo.cmake)
utts_embed_appinfo(UltraTTS DESCRIPTION "UltraTTS Text to Speech Reader" ICON Linux/UltraTTS.png)

add_custom_command(TARGET UltraTTS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${UTTS_OUTPUT_DIR}/lib" "${UTTS_OUTPUT_DIR}/voices" "${UTTS_OUTPUT_DIR}/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${UTTS_ORT_LIB}" "${UTTS_OUTPUT_DIR}/lib/libonnxruntime.so.1"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${UTTS_ESPEAK_DATA}" "${UTTS_OUTPUT_DIR}/espeak-ng-data"
    # Tesseract's language data for the screen OCR: English and German to start
    # with, the others are downloaded from the options dialog.
    COMMAND ${CMAKE_COMMAND} -E make_directory "${UTTS_OUTPUT_DIR}/ocr"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${UTTS_TESSDATA}/eng.traineddata" "${UTTS_TESSDATA}/deu.traineddata" "${UTTS_OUTPUT_DIR}/ocr"
    COMMAND ${CMAKE_COMMAND}
        -DOUT=${UTTS_OUTPUT_DIR}/licenses
        -DSRC=${CMAKE_SOURCE_DIR}
        -DPIPER=${piper_src_SOURCE_DIR}
        -DOPENJTALK=${CMAKE_BINARY_DIR}/_deps/open_jtalk/src/openjtalk_external
        -DSONIC=${sonic_src_SOURCE_DIR}
        -DMINIAUDIO=${miniaudio_src_SOURCE_DIR}
        -DCLD=${cld_src_SOURCE_DIR}
        -DORT=${UTTS_ORT_DIR}
        -DESPEAK=${CMAKE_BINARY_DIR}/_deps/espeak-ng/src/espeak_ng_external
        -DTHIRDPARTY=${UTTS_3RDPARTY}
        -P "${CMAKE_SOURCE_DIR}/cmake/CopyLicenses.cmake"
    VERBATIM)

if(UTTS_BUNDLE)
    add_custom_command(TARGET UltraTTS POST_BUILD
        COMMAND "${CMAKE_SOURCE_DIR}/Linux/deploy-linux.sh" "${UTTS_OUTPUT_DIR}" "${UTTS_QT_PREFIX}" "$<TARGET_FILE:UltraTTS>"
        VERBATIM)
endif()

# ---- headless test of the speech path -------------------------------------------

add_executable(synthtest EXCLUDE_FROM_ALL
    Linux/synthtest.cpp
    UltraTTS/Piper/PiperSynth.cpp
    UltraTTS/Piper/AudioPlayer.cpp)
set_target_properties(synthtest PROPERTIES
    AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    BUILD_WITH_INSTALL_RPATH FALSE)
target_link_libraries(synthtest PRIVATE utts_piper utts_audio)
