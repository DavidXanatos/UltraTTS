#
# Third-party code for the Linux build.
#
# All of it is in the repository, under 3rdparty/ - nothing is downloaded, so a
# source archive builds offline with nothing but Qt and a compiler. With one
# exception it is compiled into the UltraTTS binary:
#
#   libpiper         GPL-3.0      the neural TTS engine (OHF-Voice/piper1-gpl)
#   espeak-ng        GPL-3.0+     turns text into phonemes for Piper, static
#   open_jtalk       BSD-3        the same for Japanese voices, static
#   sonic            Apache-2.0   speech time-stretching for high reading rates
#   miniaudio        MIT-0        audio output; loads PulseAudio/ALSA at run time
#   cld              BSD-3        language detection
#   tesseract        Apache-2.0   OCR, for reading text off the screen
#   leptonica        BSD-2        the image library Tesseract is built on
#   onnxruntime      MIT          the exception: Microsoft's prebuilt shared
#                                 library, shipped as lib/libonnxruntime.so.1
#
# Where each comes from, at which version, and how to update one is written
# down in 3rdparty/README.md. The Windows x64 build uses the same sources,
# through the project files in 3rdparty/vs.
#
# Which Piper: the original rhasspy/piper (MIT) is archived, and its C++ code
# no longer loads the voices currently published - German thorsten, for one,
# now has diphthongs as single phonemes, which that code rejects outright.
# piper1-gpl is the same project continued by the same author, with a proper C
# library. It is GPL-3.0, which is what UltraTTS is licensed under anyway.
#
# onnxruntime is taken prebuilt because building it takes the better part of an
# hour, and the official binary is already built for old systems (glibc 2.27).
# The files are the ones from the NuGet package Microsoft.ML.OnnxRuntime.
#
include(ExternalProject)

set(UTTS_3RDPARTY "${CMAKE_SOURCE_DIR}/3rdparty")

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(UTTS_ORT_RID "linux-x64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(UTTS_ORT_RID "linux-arm64")
else()
    message(FATAL_ERROR "No prebuilt onnxruntime for ${CMAKE_SYSTEM_PROCESSOR} in 3rdparty/onnxruntime/lib")
endif()

# ---- sources ---------------------------------------------------------------
#
# None of these is added as a subdirectory. Their own build files bring install
# rules, tests and global options that have no business in this project; the
# handful of source files needed are listed below instead.
#
set(piper_src_SOURCE_DIR "${UTTS_3RDPARTY}/piper")
set(sonic_src_SOURCE_DIR "${UTTS_3RDPARTY}/sonic")
set(miniaudio_src_SOURCE_DIR "${UTTS_3RDPARTY}/miniaudio")
set(cld_src_SOURCE_DIR "${UTTS_3RDPARTY}/cld")

foreach(_dir piper/libpiper/src sonic miniaudio cld/src espeak-ng/src open_jtalk/src onnxruntime/include)
    if(NOT EXISTS "${UTTS_3RDPARTY}/${_dir}")
        message(FATAL_ERROR "3rdparty/${_dir} is missing - the source tree is incomplete")
    endif()
endforeach()

# ---- onnxruntime (prebuilt) -------------------------------------------------

set(UTTS_ORT_DIR "${UTTS_3RDPARTY}/onnxruntime")
set(UTTS_ORT_LIB "${UTTS_ORT_DIR}/lib/${UTTS_ORT_RID}/libonnxruntime.so")

if(NOT EXISTS "${UTTS_ORT_LIB}")
    message(FATAL_ERROR "${UTTS_ORT_LIB} is missing - the source tree is incomplete")
endif()

add_library(utts_onnxruntime SHARED IMPORTED GLOBAL)
set_target_properties(utts_onnxruntime PROPERTIES
    IMPORTED_LOCATION "${UTTS_ORT_LIB}"
    IMPORTED_SONAME "libonnxruntime.so.1"
    INTERFACE_INCLUDE_DIRECTORIES "${UTTS_ORT_DIR}/include")

# ---- espeak-ng (static, built as an external project) -----------------------
#
# Its build also compiles the phoneme tables and dictionaries, which needs the
# freshly built espeak-ng program to run - hence a real build rather than a list
# of sources. The sources are copied from 3rdparty/espeak-ng into the build
# tree first (that is what a directory as URL does), so the build cannot leave
# anything behind in the repository.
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
    URL "${UTTS_3RDPARTY}/espeak-ng"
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
# Copied into the build tree like espeak-ng, and here it matters: open_jtalk's
# build writes a generated mecab/src/config.h into its source directory.
#
set(_ojt_prefix "${CMAKE_BINARY_DIR}/_deps/open_jtalk")
set(_ojt_src "${_ojt_prefix}/src/openjtalk_external/src")
set(UTTS_OPENJTALK_LIB "${_ojt_prefix}/src/openjtalk_external-build/libopenjtalk.a")

ExternalProject_Add(openjtalk_external
    URL "${UTTS_3RDPARTY}/open_jtalk"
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
# archive; libpiper's own build file would make a shared library and download
# all of the above.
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
# This is 3rdparty/cld, the current upstream code. The cld directory at the top
# of the repository is an older copy with its own Visual Studio project, which
# the Windows builds use.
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

# ---- Leptonica + Tesseract (screen OCR) ----------------------------------------
#
# Reads text off the screen, see Ocr.md. Both are compiled from their source
# files directly, with the configuration headers in 3rdparty/vs that the Visual
# Studio build uses as well - the same library on both platforms, and nothing
# of their own build systems' options, install rules and library searches.
#
# Leptonica is built without any image file format, and so needs no zlib,
# libpng, libjpeg or libtiff: Tesseract is handed its images as raw pixels.
#
# Tesseract picks its SIMD code at run time. Each variant is one file compiled
# for its instruction set and nothing else is, so the program still runs on a
# processor having none of them.
#
foreach(_dir leptonica/src tesseract/src tesseract/include vs/leptonica vs/tesseract tessdata)
    if(NOT EXISTS "${UTTS_3RDPARTY}/${_dir}")
        message(FATAL_ERROR "3rdparty/${_dir} is missing - the source tree is incomplete")
    endif()
endforeach()

set(_lept "${UTTS_3RDPARTY}/leptonica")
set(_tess "${UTTS_3RDPARTY}/tesseract")

file(GLOB _lept_sources CONFIGURE_DEPENDS "${_lept}/src/*.c")

add_library(utts_leptonica STATIC ${_lept_sources})
target_compile_definitions(utts_leptonica PRIVATE HAVE_CONFIG_H _GNU_SOURCE)
target_include_directories(utts_leptonica PRIVATE "${UTTS_3RDPARTY}/vs/leptonica")
target_include_directories(utts_leptonica SYSTEM PUBLIC "${_lept}/src" "${UTTS_3RDPARTY}/vs/leptonica")
target_compile_options(utts_leptonica PRIVATE -w)
target_link_libraries(utts_leptonica PUBLIC m)

# Every source of the library: not the command line program, not the debug
# viewer's painting program, and of the SIMD files only those for this target.
file(GLOB_RECURSE _tess_sources CONFIGURE_DEPENDS "${_tess}/src/*.cpp")
list(FILTER _tess_sources EXCLUDE REGEX "/src/(tesseract|svpaint)\\.cpp$")
list(FILTER _tess_sources EXCLUDE REGEX "/src/training/")
list(FILTER _tess_sources EXCLUDE REGEX "/src/arch/[a-z]+(avx|avx2|avx512|fma|sse|neon|rvv)\\.cpp$")

set(_tess_arch "${_tess}/src/arch")
set(_tess_simd_defs "")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(_tess_simd
        dotproductsse.cpp       -msse4.1
        intsimdmatrixsse.cpp    -msse4.1
        dotproductavx.cpp       -mavx
        dotproductfma.cpp       -mfma
        functionsavx2.cpp       -mavx2
        intsimdmatrixavx2.cpp   -mavx2
        dotproductavx512.cpp    -mavx512f)
    set(_tess_simd_defs HAVE_SSE4_1 HAVE_AVX HAVE_AVX2 HAVE_FMA HAVE_AVX512F)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    # NEON is part of every 64-bit ARM processor; no flag needed.
    set(_tess_simd
        dotproductneon.cpp      ""
        functionsneon.cpp       ""
        intsimdmatrixneon.cpp   "")
    set(_tess_simd_defs HAVE_NEON)
else()
    set(_tess_simd "")
endif()

while(_tess_simd)
    list(POP_FRONT _tess_simd _file _flag)
    list(APPEND _tess_sources "${_tess_arch}/${_file}")
    if(_flag)
        set_source_files_properties("${_tess_arch}/${_file}" PROPERTIES COMPILE_OPTIONS "${_flag}")
    endif()
endwhile()

add_library(utts_tesseract STATIC ${_tess_sources})
target_compile_definitions(utts_tesseract PRIVATE HAVE_CONFIG_H CMAKE_BUILD ${_tess_simd_defs})
target_include_directories(utts_tesseract PRIVATE
    "${_tess}/src/api" "${_tess}/src/arch" "${_tess}/src/ccmain" "${_tess}/src/ccstruct"
    "${_tess}/src/ccutil" "${_tess}/src/classify" "${_tess}/src/cutil" "${_tess}/src/dict"
    "${_tess}/src/lstm" "${_tess}/src/textord" "${_tess}/src/viewer" "${_tess}/src/wordrec")
target_include_directories(utts_tesseract SYSTEM PUBLIC "${UTTS_3RDPARTY}/vs/tesseract" "${_tess}/include")
target_compile_options(utts_tesseract PRIVATE -w)
target_link_libraries(utts_tesseract PUBLIC utts_leptonica Threads::Threads)

set(UTTS_TESSDATA "${UTTS_3RDPARTY}/tessdata")
