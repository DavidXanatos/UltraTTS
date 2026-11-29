# Third-party code

Everything UltraTTS's Piper builds need besides Qt and a compiler - Piper for
the speech, Tesseract for reading text off the screen. Nothing is
downloaded while building - a source archive of the repository builds offline,
on Linux (CMake) and on Windows x64 (`UltraTTS.sln`) alike. Both use the same
sources from here.

| Directory | What | License | Version |
|---|---|---|---|
| `piper/` | libpiper, the neural TTS engine | GPL-3.0 | [OHF-Voice/piper1-gpl](https://github.com/OHF-Voice/piper1-gpl) `ed9beda3d9c9afab03f6b61e06eb76b2d56e03dc` (2026-11-28, past v1.8.0) |
| `espeak-ng/` | text to phonemes | GPL-3.0+ | [espeak-ng/espeak-ng](https://github.com/espeak-ng/espeak-ng) `212928b394a96e8fd2096616bfd54e17845c48f6` - the commit libpiper pins |
| `open_jtalk/` | the same for Japanese voices | BSD-3 | [tsukumijima/open_jtalk](https://github.com/tsukumijima/open_jtalk) `4a1ef70897689d2ee6b8f9be35454a3a4b15b289` |
| `sonic/` | time-stretching for high reading rates | Apache-2.0 | [waywardgeek/sonic](https://github.com/waywardgeek/sonic) `b93885dcb70aae50c6f76b0fe4e0868f029a077e` |
| `miniaudio/` | audio output | MIT-0 | [mackron/miniaudio](https://github.com/mackron/miniaudio) `877ea4a7c2601c7b0f2a44e83dfac42e6470fea6` (0.11.26) |
| `cld/` | language detection, for the Linux build | BSD-3 | [mikemccand/chromium-compact-language-detector](https://github.com/mikemccand/chromium-compact-language-detector) `76e014bbd578ad9c8dbfc06ef115a7612533bd54` |
| `onnxruntime/` | runs the voice models - **prebuilt** | MIT | 1.22.0, from the NuGet package `Microsoft.ML.OnnxRuntime` |
| `espeak-ng-data/` | espeak-ng's compiled pronunciation data - **generated** | GPL-3.0+ | built from `espeak-ng/`, see below |
| `tesseract/` | OCR engine, for reading from the screen | Apache-2.0 | [tesseract-ocr/tesseract](https://github.com/tesseract-ocr/tesseract) 5.5.5, `9a4ea5129422277b3bf316e2c29bd57544981aae` |
| `leptonica/` | image library Tesseract is built on | BSD-2 | [DanBloomberg/leptonica](https://github.com/DanBloomberg/leptonica) 1.87.0, `13275a278eb55b5746e33f95fbf5a2c8f604b3ab` |
| `tessdata/` | Tesseract's language data for English and German - **data** | Apache-2.0 | [tesseract-ocr/tessdata_fast](https://github.com/tesseract-ocr/tessdata_fast) `87416418657359cb625c412a48b6e1d6d41c29bd` |
| `vs/` | Visual Studio projects for the above | | ours |

The sources are unmodified. What was left out is what no build here touches:

- `piper/`: only `libpiper/` (without its command line program and tests), the
  licenses, and `setup.py`, which the CMake build reads the version from.
- `espeak-ng/`: without `android/`, `docs/`, `emscripten/`, `fastlane/`.
- `open_jtalk/`: without `src/mecab-naist-jdic/`, the 100 MB source of the
  Japanese dictionary. A Japanese voice needs the compiled dictionary at run
  time, see `Linux/README.md`.
- `sonic/`, `miniaudio/`: the one or two files that are the library.
- `tesseract/`: without `src/training/`, the unit tests, the documentation and
  the packaging for other systems. Its CMake files are kept.
- `leptonica/`: without `prog/`, its test programs and their images. Its CMake
  files are kept.

## The two things that are not source

**onnxruntime** is Microsoft's official binary: building it takes the better
part of an hour and a toolchain of its own. `onnxruntime/include` has the
headers, `onnxruntime/lib/<platform>` the library for `win-x64`, `linux-x64`
and `linux-arm64`, all taken from `runtimes/<platform>/native` of the one NuGet
package (SHA256 `d571e63a2329baacb713f441e65ad75284de354db6e1ac435fe4bebbb417986a`).

**espeak-ng-data** is what espeak-ng's build compiles from `espeak-ng/phsource`
and `espeak-ng/dictsource` by running the freshly built `espeak-ng` program
some hundred times. The Linux build does that itself, as part of its CMake
build. The Visual Studio build takes the finished data from here instead, so
that it needs neither CMake nor that detour. It is the same on every platform.
`update-espeak-ng-data.cmd` regenerates it (needs CMake, works offline); run it
after changing anything under `espeak-ng/`.

## How they are built

**Linux** - `cmake/ThirdParty.cmake`. libpiper, sonic, miniaudio and cld are
compiled from here directly. espeak-ng and open_jtalk are built with their own
CMake files, from a copy made in the build tree - open_jtalk's build writes a
generated header into its source directory, which should not end up here.
Leptonica and Tesseract are compiled from their source files directly as well,
every `.c` and `.cpp` as described for Windows below, with the configuration
headers in `vs/leptonica` and `vs/tesseract`; new or removed upstream files
are picked up without anything to edit.

**Windows x64** - the projects in `vs/`, part of `UltraTTS.sln` and built only
in the x64 configurations:

| Project | Builds |
|---|---|
| `vs/espeak-ng.vcxproj` | `espeak-ng.lib`, including the ucd-tools it needs |
| `vs/openjtalk.vcxproj` | `openjtalk.lib` |
| `vs/piper.vcxproj` | `piper.lib`: libpiper, sonic and miniaudio |
| `vs/leptonica.vcxproj` | `leptonica.lib`: every `.c` in `leptonica/src` |
| `vs/tesseract.vcxproj` | `tesseract.lib`: the library without its command line program and training tools |

`vs/espeak-ng/config.h` and `vs/openjtalk/config.h` are the headers the
libraries' own build systems would generate, for MSVC. `vs/leptonica/` and
`vs/tesseract/` hold the same for those two (`config_auto.h`, `endianness.h`,
`tesseract/version.h`), written so that a Linux build can use them as well.

Leptonica is built without any of the image file formats, and so without zlib,
libpng, libjpeg and libtiff: Tesseract is handed its images as raw pixels.
Tesseract is built with all its SIMD variants (SSE4.1, AVX, AVX2, FMA,
AVX-512) - the files in `tesseract/src/arch`, each compiled with the
instruction set it is for - and picks one at run time. `vs/copy-runtime.cmd`
is the post-build step of UltraTTS that puts `onnxruntime.dll`,
`espeak-ng-data`, the OCR languages (as `ocr`) and the licenses next to the executable.

The 32-bit Windows build (SAPI) uses nothing from this directory; its screen
OCR is the one built into Windows. The `cld`
directory at the top of the repository is an older copy of cld with its own
Visual Studio project; both Windows builds use that one.

## Updating one

Replace the directory with the new upstream sources, trimmed as above, and
note the commit in the table. Then:

- `piper/`: the version in `vs/piper.vcxproj` (`PIPER_VERSION`) should match
  `piper/setup.py`. If libpiper moved to a newer espeak-ng or open_jtalk,
  update those to the commits its `libpiper/CMakeLists.txt` names.
- `espeak-ng/`: run `update-espeak-ng-data.cmd`. If source files were added or
  removed upstream (`src/libespeak-ng/CMakeLists.txt`), do the same in
  `vs/espeak-ng.vcxproj`.
- `open_jtalk/`: the same for `vs/openjtalk.vcxproj`, which lists every `.c`
  and `.cpp` of the directories its `src/CMakeLists.txt` names.
- `onnxruntime/`: headers and all three libraries from the same package.
- `tesseract/`: the version in `vs/tesseract/config_auto.h` and
  `vs/tesseract/tesseract/version.h`. If source files were added or removed
  upstream (`cmake/SourceLists.cmake`), do the same in `vs/tesseract.vcxproj`:
  it lists every `.cpp` under `src/` but `tesseract.cpp`, `svpaint.cpp` and
  the NEON and RVV files.
- `leptonica/`: `vs/leptonica.vcxproj` lists every `.c` in `src/`.
- `tessdata/`: any `.traineddata` put here ships with the program, in its `ocr` directory.
