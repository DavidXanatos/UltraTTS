# Third-party code

Everything UltraTTS's Piper builds need besides Qt and a compiler. Nothing is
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
| `vs/` | Visual Studio projects for the above | | ours |

The sources are unmodified. What was left out is what no build here touches:

- `piper/`: only `libpiper/` (without its command line program and tests), the
  licenses, and `setup.py`, which the CMake build reads the version from.
- `espeak-ng/`: without `android/`, `docs/`, `emscripten/`, `fastlane/`.
- `open_jtalk/`: without `src/mecab-naist-jdic/`, the 100 MB source of the
  Japanese dictionary. A Japanese voice needs the compiled dictionary at run
  time, see `Linux/README.md`.
- `sonic/`, `miniaudio/`: the one or two files that are the library.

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

**Windows x64** - the projects in `vs/`, part of `UltraTTS.sln` and built only
in the x64 configurations:

| Project | Builds |
|---|---|
| `vs/espeak-ng.vcxproj` | `espeak-ng.lib`, including the ucd-tools it needs |
| `vs/openjtalk.vcxproj` | `openjtalk.lib` |
| `vs/piper.vcxproj` | `piper.lib`: libpiper, sonic and miniaudio |

`vs/espeak-ng/config.h` and `vs/openjtalk/config.h` are the headers the
libraries' own build systems would generate, for MSVC. `vs/copy-runtime.cmd`
is the post-build step of UltraTTS that puts `onnxruntime.dll`,
`espeak-ng-data` and the licenses next to the executable.

The 32-bit Windows build (SAPI) uses nothing from this directory. The `cld`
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
