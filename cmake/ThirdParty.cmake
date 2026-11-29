#
# Third-party code for the Linux build.
#
# Everything is pinned to a commit or a version with a hash, fetched once into
# the build tree, and - with one exception - compiled into the UltraTTS binary:
#
#   libpiper         GPL-3.0      the neural TTS engine (OHF-Voice/piper1-gpl)
#   espeak-ng        GPL-3.0+     turns text into phonemes for Piper, static
#   open_jtalk       BSD-3        the same for Japanese voices, static
#   sonic            Apache-2.0   speech time-stretching for high reading rates
#   miniaudio        MIT-0        audio output; loads PulseAudio/ALSA at run time
#   cld              BSD-3        language detection (same code as on Windows)
#   onnxruntime      MIT          the exception: Microsoft's prebuilt shared
#                                 library, shipped as lib/libonnxruntime.so.1
#
# Which Piper: the original rhasspy/piper (MIT) is archived, and its C++ code
# no longer loads the voices currently published - German thorsten, for one,
# now has diphthongs as single phonemes, which that code rejects outright.
# piper1-gpl is the same project continued by the same author, with a proper C
# library. It is GPL-3.0, which is what UltraTTS is licensed under anyway.
#
# onnxruntime is taken prebuilt because building it takes the better part of an
# hour, and the official binary is already built for old systems (glibc 2.27).
# It comes from the NuGet package, the one official distribution that carries
# both the library and the headers; libpiper's own build gets it there too.
#
include(FetchContent)
include(ExternalProject)

set(FETCHCONTENT_QUIET ON)

set(UTTS_ONNXRUNTIME_VERSION "1.22.0" CACHE STRING "onnxruntime version (NuGet Microsoft.ML.OnnxRuntime)")
set(UTTS_ONNXRUNTIME_SHA256 "" CACHE STRING "expected SHA256 of the onnxruntime package; empty uses the built-in one for the default version")

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(UTTS_ORT_RID "linux-x64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(UTTS_ORT_RID "linux-arm64")
else()
    message(FATAL_ERROR "No prebuilt onnxruntime for ${CMAKE_SYSTEM_PROCESSOR}")
endif()

# ---- sources ---------------------------------------------------------------

FetchContent_Declare(piper_src
    GIT_REPOSITORY https://github.com/OHF-Voice/piper1-gpl.git
    # 2026-11-28, past v1.8.0: the first libpiper that handles vowel clusters
    GIT_TAG ed9beda3d9c9afab03f6b61e06eb76b2d56e03dc
    SOURCE_SUBDIR _none_)
FetchContent_Declare(sonic_src
    GIT_REPOSITORY https://github.com/waywardgeek/sonic.git
    GIT_TAG b93885dcb70aae50c6f76b0fe4e0868f029a077e
    SOURCE_SUBDIR _none_)
FetchContent_Declare(miniaudio_src
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 877ea4a7c2601c7b0f2a44e83dfac42e6470fea6
    SOURCE_SUBDIR _none_) # 0.11.26
FetchContent_Declare(cld_src
    GIT_REPOSITORY https://github.com/mikemccand/chromium-compact-language-detector.git
    GIT_TAG 76e014bbd578ad9c8dbfc06ef115a7612533bd54
    SOURCE_SUBDIR _none_)

#
# Fetched only - none of these is added as a subdirectory, which is what the
# SOURCE_SUBDIR pointing nowhere is for. Their own build files bring install
# rules, tests and global options that have no business in this project; the
# handful of source files needed are listed below instead.
#
message(STATUS "Fetching third-party sources")
FetchContent_MakeAvailable(piper_src sonic_src miniaudio_src cld_src)

# ---- onnxruntime (prebuilt) -------------------------------------------------

if(UTTS_ONNXRUNTIME_SHA256)
    set(_ort_hash "${UTTS_ONNXRUNTIME_SHA256}")
elseif(UTTS_ONNXRUNTIME_VERSION STREQUAL "1.22.0")
    set(_ort_hash "d571e63a2329baacb713f441e65ad75284de354db6e1ac435fe4bebbb417986a")
else()
    set(_ort_hash "")
endif()

set(_ort_pkg "${CMAKE_BINARY_DIR}/_deps/onnxruntime-${UTTS_ONNXRUNTIME_VERSION}.nupkg")
set(UTTS_ORT_DIR "${CMAKE_BINARY_DIR}/_deps/onnxruntime-${UTTS_ONNXRUNTIME_VERSION}")
set(UTTS_ORT_LIB "${UTTS_ORT_DIR}/runtimes/${UTTS_ORT_RID}/native/libonnxruntime.so")

if(NOT EXISTS "${UTTS_ORT_LIB}")
    set(_ort_url "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/${UTTS_ONNXRUNTIME_VERSION}/microsoft.ml.onnxruntime.${UTTS_ONNXRUNTIME_VERSION}.nupkg")
    message(STATUS "Fetching onnxruntime ${UTTS_ONNXRUNTIME_VERSION}")
    if(_ort_hash)
        file(DOWNLOAD "${_ort_url}" "${_ort_pkg}" EXPECTED_HASH SHA256=${_ort_hash} STATUS _ort_status)
    else()
        file(DOWNLOAD "${_ort_url}" "${_ort_pkg}" STATUS _ort_status)
    endif()
    list(GET _ort_status 0 _ort_code)
    if(NOT _ort_code EQUAL 0)
        file(REMOVE "${_ort_pkg}")
        message(FATAL_ERROR "Downloading onnxruntime failed: ${_ort_status}")
    endif()
    # A .nupkg is a zip archive.
    file(ARCHIVE_EXTRACT INPUT "${_ort_pkg}" DESTINATION "${UTTS_ORT_DIR}"
        PATTERNS "runtimes/${UTTS_ORT_RID}/native/libonnxruntime.so" "build/native/include/*" "LICENSE" "ThirdPartyNotices.txt")
    file(REMOVE "${_ort_pkg}")
endif()

add_library(utts_onnxruntime SHARED IMPORTED GLOBAL)
set_target_properties(utts_onnxruntime PROPERTIES
    IMPORTED_LOCATION "${UTTS_ORT_LIB}"
    IMPORTED_SONAME "libonnxruntime.so.1"
    INTERFACE_INCLUDE_DIRECTORIES "${UTTS_ORT_DIR}/build/native/include")

# ---- espeak-ng (static, built as an external project) -----------------------
#
# Its build also compiles the phoneme tables and dictionaries, which needs the
# freshly built espeak-ng program to run - hence a real build rather than a list
# of sources. The commit is the one libpiper's own build pins.
#
# espeak-ng's install rules cover the shared library only, so the static
# archives are used from where its build leaves them.
#
set(UTTS_ESPEAK_PREFIX "${CMAKE_BINARY_DIR}/espeak-ng")
set(_espeak_build "${CMAKE_BINARY_DIR}/_deps/espeak-ng/src/espeak_ng_external-build")
set(_espeak_source "${CMAKE_BINARY_DIR}/_deps/espeak-ng/src/espeak_ng_external")
set(UTTS_ESPEAK_LIB "${_espeak_build}/src/libespeak-ng/libespeak-ng.a")
set(UTTS_ESPEAK_UCD "${_espeak_build}/src/ucd-tools/libucd.a")
set(_espeak_flags "-D_FILE_OFFSET_BITS=64 -DN_PATH_HOME=4096 -I${_espeak_source}/src/ucd-tools/src/include -w")

ExternalProject_Add(espeak_ng_external
    URL "https://github.com/espeak-ng/espeak-ng/archive/212928b394a96e8fd2096616bfd54e17845c48f6.zip"
    URL_HASH SHA256=abe04978a2ed21623153d713a5151342673ced9f67773b72a129b39396ea9b74
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    PREFIX "${CMAKE_BINARY_DIR}/_deps/espeak-ng"
    CMAKE_ARGS
        -DCMAKE_INSTALL_PREFIX:PATH=${UTTS_ESPEAK_PREFIX}
        -DCMAKE_INSTALL_LIBDIR:PATH=lib
        -DCMAKE_BUILD_TYPE:STRING=Release
        -DCMAKE_C_COMPILER:FILEPATH=${CMAKE_C_COMPILER}
        -DCMAKE_CXX_COMPILER:FILEPATH=${CMAKE_CXX_COMPILER}
        -DCMAKE_POSITION_INDEPENDENT_CODE:BOOL=ON
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5
        -DBUILD_SHARED_LIBS:BOOL=OFF
        # Naming a sonic keeps espeak-ng's build from cloning its own copy;
        # with USE_LIBSONIC off it is not used either way.
        -DSONIC_INC:PATH=${sonic_src_SOURCE_DIR}
        -DSONIC_LIB:STRING=unused
        -DUSE_ASYNC:BOOL=OFF
        -DUSE_MBROLA:BOOL=OFF
        -DUSE_LIBSONIC:BOOL=OFF
        -DUSE_LIBPCAUDIO:BOOL=OFF
        -DUSE_KLATT:BOOL=OFF
        -DUSE_SPEECHPLAYER:BOOL=OFF
        -DEXTRA_cmn:BOOL=ON
        -DEXTRA_ru:BOOL=ON
        "-DCMAKE_C_FLAGS:STRING=${_espeak_flags}"
        "-DCMAKE_CXX_FLAGS:STRING=${_espeak_flags}"
    BUILD_BYPRODUCTS "${UTTS_ESPEAK_LIB}" "${UTTS_ESPEAK_UCD}"
    LOG_CONFIGURE ON LOG_BUILD ON LOG_INSTALL ON LOG_OUTPUT_ON_FAILURE ON
)

file(MAKE_DIRECTORY "${UTTS_ESPEAK_PREFIX}/include")

add_library(utts_espeak STATIC IMPORTED GLOBAL)
set_target_properties(utts_espeak PROPERTIES
    IMPORTED_LOCATION "${UTTS_ESPEAK_LIB}"
    INTERFACE_INCLUDE_DIRECTORIES "${UTTS_ESPEAK_PREFIX}/include"
    INTERFACE_LINK_LIBRARIES "${UTTS_ESPEAK_UCD}")
add_dependencies(utts_espeak espeak_ng_external)

# ---- open_jtalk (static) --------------------------------------------------------
#
# The Japanese text frontend libpiper is written against. Only the library is
# built in; a Japanese voice additionally needs the OpenJTalk dictionary, which
# is large and therefore not shipped - see Linux/README.md.
#
set(_ojt_prefix "${CMAKE_BINARY_DIR}/_deps/open_jtalk")
set(_ojt_src "${_ojt_prefix}/src/openjtalk_external/src")
set(UTTS_OPENJTALK_LIB "${_ojt_prefix}/src/openjtalk_external-build/libopenjtalk.a")

ExternalProject_Add(openjtalk_external
    URL "https://github.com/tsukumijima/open_jtalk/archive/4a1ef70897689d2ee6b8f9be35454a3a4b15b289.zip"
    URL_HASH SHA256=fe4f55591f172f44886c323f36aaa1daf285b01638f6a9eaab0eaf41b9b2e7c3
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    PREFIX "${_ojt_prefix}"
    SOURCE_SUBDIR src
    CMAKE_ARGS
        -DCMAKE_BUILD_TYPE:STRING=Release
        -DCMAKE_C_COMPILER:FILEPATH=${CMAKE_C_COMPILER}
        -DCMAKE_CXX_COMPILER:FILEPATH=${CMAKE_CXX_COMPILER}
        -DCMAKE_POSITION_INDEPENDENT_CODE:BOOL=ON
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5
        -DBUILD_SHARED_LIBS:BOOL=OFF
        "-DCMAKE_C_FLAGS:STRING=-w"
        "-DCMAKE_CXX_FLAGS:STRING=-w"
    BUILD_BYPRODUCTS "${UTTS_OPENJTALK_LIB}"
    INSTALL_COMMAND ""
    LOG_CONFIGURE ON LOG_BUILD ON LOG_OUTPUT_ON_FAILURE ON
)

set(_ojt_includes "")
foreach(_d jpcommon mecab/src mecab2njd njd njd2jpcommon njd_set_accent_phrase njd_set_accent_type
        njd_set_digit njd_set_long_vowel njd_set_pronunciation njd_set_unvoiced_vowel text2mecab)
    file(MAKE_DIRECTORY "${_ojt_src}/${_d}")
    list(APPEND _ojt_includes "${_ojt_src}/${_d}")
endforeach()

add_library(utts_openjtalk STATIC IMPORTED GLOBAL)
set_target_properties(utts_openjtalk PROPERTIES
    IMPORTED_LOCATION "${UTTS_OPENJTALK_LIB}"
    INTERFACE_INCLUDE_DIRECTORIES "${_ojt_includes}")
add_dependencies(utts_openjtalk openjtalk_external)

# ---- libpiper ------------------------------------------------------------------
#
# The three source files of the library, compiled straight into a static
# archive; libpiper's own build file would make a shared library and fetch all
# of the above a second time.
#
set(_libpiper "${piper_src_SOURCE_DIR}/libpiper")

file(READ "${piper_src_SOURCE_DIR}/setup.py" _piper_setup)
string(REGEX MATCH "version=\"([0-9]+\\.[0-9]+\\.[0-9]+)\"" _ "${_piper_setup}")
set(UTTS_PIPER_VERSION "${CMAKE_MATCH_1}")

add_library(utts_piper STATIC
    "${_libpiper}/src/piper.cpp"
    "${_libpiper}/src/chinese_phonemizer.cpp"
    "${_libpiper}/src/japanese_phonemizer.cpp"
)
target_include_directories(utts_piper SYSTEM PUBLIC "${_libpiper}/include")
target_include_directories(utts_piper PRIVATE "${_libpiper}/src")
target_compile_definitions(utts_piper PRIVATE PIPER_VERSION="${UTTS_PIPER_VERSION}")
target_compile_options(utts_piper PRIVATE -w)
target_link_libraries(utts_piper PUBLIC utts_espeak utts_openjtalk utts_onnxruntime)

# ---- sonic + miniaudio --------------------------------------------------------

add_library(utts_audio STATIC
    "${sonic_src_SOURCE_DIR}/sonic.c"
    "${CMAKE_CURRENT_LIST_DIR}/miniaudio_impl.c"
)
target_include_directories(utts_audio SYSTEM PUBLIC
    "${sonic_src_SOURCE_DIR}"
    "${miniaudio_src_SOURCE_DIR}"
)
target_compile_options(utts_audio PRIVATE -w)
find_package(Threads REQUIRED)
target_link_libraries(utts_audio PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)

# ---- cld ------------------------------------------------------------------------
#
# Utils/LangDetect.cpp includes "../cld/encodings/...", written for a cld
# checkout sitting next to the Utils directory. A link in the build tree stands
# in for that; the extra "sub" level is what makes "../cld" resolve to it.
#
set(_cld "${cld_src_SOURCE_DIR}/src")
set(UTTS_CLD_FAKE_INC "${CMAKE_BINARY_DIR}/_deps/cldinc")
file(MAKE_DIRECTORY "${UTTS_CLD_FAKE_INC}/sub")
file(CREATE_LINK "${_cld}" "${UTTS_CLD_FAKE_INC}/cld" SYMBOLIC)

add_library(utts_cld STATIC
    "${_cld}/encodings/compact_lang_det/cldutil.cc"
    "${_cld}/encodings/compact_lang_det/cldutil_dbg_empty.cc"
    "${_cld}/encodings/compact_lang_det/compact_lang_det.cc"
    "${_cld}/encodings/compact_lang_det/compact_lang_det_impl.cc"
    "${_cld}/encodings/compact_lang_det/ext_lang_enc.cc"
    "${_cld}/encodings/compact_lang_det/getonescriptspan.cc"
    "${_cld}/encodings/compact_lang_det/letterscript_enum.cc"
    "${_cld}/encodings/compact_lang_det/tote.cc"
    "${_cld}/encodings/compact_lang_det/generated/cld_generated_score_quadchrome_0406.cc"
    "${_cld}/encodings/compact_lang_det/generated/compact_lang_det_generated_cjkbis_0.cc"
    "${_cld}/encodings/compact_lang_det/generated/compact_lang_det_generated_ctjkvz.cc"
    "${_cld}/encodings/compact_lang_det/generated/compact_lang_det_generated_deltaoctachrome.cc"
    "${_cld}/encodings/compact_lang_det/generated/compact_lang_det_generated_quadschrome.cc"
    "${_cld}/encodings/compact_lang_det/win/cld_htmlutils_windows.cc"
    "${_cld}/encodings/compact_lang_det/win/cld_unilib_windows.cc"
    "${_cld}/encodings/compact_lang_det/win/cld_utf8statetable.cc"
    "${_cld}/encodings/compact_lang_det/win/cld_utf8utils_windows.cc"
    "${_cld}/encodings/internal/encodings.cc"
    "${_cld}/languages/internal/languages.cc"
)
# CLD_WINDOWS selects the dependency-free implementation of cld's helpers, not
# anything Windows-specific; the project's own Makefile.am sets it on Linux too.
target_compile_definitions(utts_cld PRIVATE CLD_WINDOWS)
target_include_directories(utts_cld SYSTEM PUBLIC "${_cld}" "${UTTS_CLD_FAKE_INC}/sub")
target_compile_options(utts_cld PRIVATE -w -fpermissive)

# ---- run-time data ---------------------------------------------------------------

set(UTTS_ESPEAK_DATA "${UTTS_ESPEAK_PREFIX}/share/espeak-ng-data")
