# UltraTTS for Windows, 64 bit

`UltraTTS.sln` builds two different programs:

| Solution platform | Qt | Speech |
|---|---|---|
| **x86** | Qt 5.15 (`5.15.16_msvc2022`) | SAPI 4 and SAPI 5, as always |
| **x64** | Qt 6.8 (`6.8.4_msvc2022_64`) | [Piper](https://github.com/OHF-Voice/piper1-gpl), the neural voices of the Linux build |

The x86 build stays 32 bit because SAPI 4 exists in 32 bit only. The x64 build
is the Linux build's Piper code compiled for Windows: the same voice manager,
the same voices (they are platform independent), per-voice rate and pitch. How
Piper behaves - voices, rate, the settings in `UltraTTS.ini` - is described in
`Linux/README.md`. What differs from Linux is what is Windows anyway: selected
text is fetched by sending Ctrl+C, and global hotkeys always work.

## Building

Visual Studio 2022 with the Qt VS Tools, and Qt 6.8.4 for MSVC 2022 64-bit
registered there under the name `6.8.4_msvc2022_64` (*Extensions > Qt VS Tools >
Qt Versions*). A different Qt 6 works too: change `QtInstall` in the x64
configurations of `UltraTTS.vcxproj` and `uglobalhotkey.vcxproj`, or pick it in
the project properties under *Qt Project Settings*.

Select **Release | x64** and build the solution. Nothing else is needed and
nothing is downloaded: Piper and the libraries it uses are in `3rdparty/` and
are built as part of the solution (projects `espeak-ng`, `openjtalk`, `piper`
in the *3rdparty* solution folder).

The result is `x64\Release\UltraTTS.exe`, with `onnxruntime.dll`,
`espeak-ng-data\`, `licenses\` and an empty `voices\` copied next to it. It
runs from Visual Studio as it is. To get a folder that runs anywhere, with Qt
and the VC runtime included, run `grab_release_x64.cmd`; it fills
`full_release_x64\`.

On the first start the voice manager opens, since there are no voices yet.

## The GitHub workflow

`.github/workflows/windows.yml` builds both platforms on a clean machine and
packs each into a zip - run it from the Actions tab, or push a tag starting
with `v` to also get the zips attached to that release. It does what is
described above, with two differences from a developer's machine:

- Qt is not the one from qt.io but our own build from
  [xanasoft/qt-builds](https://github.com/xanasoft/qt-builds/releases), checked
  against its SHA256: for x64 the Qt 6.8.4 patched to keep running on
  Windows 7 (the archive Sandboxie is built with), for x86 Qt 5.15.16. It is
  handed to the build as a path, `/p:QtInstall=...`, in place of the name
  registered in Qt VS Tools.
- Qt VS Tools is not installed there. The MSBuild rules it provides come from
  its stand-alone package, `qt-vsaddin-msbuild`, through the `QtMsBuild`
  environment variable.

To update Qt, change version, file name and hash in the matrix at the top of
the workflow.

**Windows 7:** the Qt used for x64 is built to run there, the x64 build as a
whole does not. `onnxruntime.dll`, which runs the voice models, needs Windows 10: it
imports `dxcore.dll`, and functions that came with Windows 8. The Windows 7
capable Qt keeps Qt from being the thing in the way, should an older
onnxruntime ever be swapped in; until then Windows 7 is served by the x86
build with SAPI.

## How the two builds share the sources

- `USE_PIPER` is defined by the x64 configurations (and by the Linux build).
  `UltraTTS/stdafx.h` derives `USE_SAPI` from its absence on Windows. Code asks
  for the engine with these two, and for the platform with `_WIN32` /
  `Q_OS_WIN` - they are no longer the same question.
- `UltraTTS/Piper/*` is excluded from the x86 build, `Sapi/TTS4.cpp` and
  `Sapi/TTS5.cpp` from the x64 build (*Excluded From Build* per platform).
- Files Qt generates go to `GeneratedFiles\` for x86 and `GeneratedFiles\x64\`
  for x64, because Qt 5 and Qt 6 generate different code.
- `UltraTTS/Piper/utf8.manifest` makes UTF-8 the code page of the x64 program.
  Piper and espeak-ng open files by `char*` name; this is what lets them open a
  voice below a folder with non-ASCII characters in its name.

**SAPI 5 in the x64 build** is possible - SAPI 5 has a 64-bit version, only
SAPI 4 does not - and deliberately not done yet. The pieces: build
`Sapi/TTS5.cpp` in x64 as well, and have `CTTS::NewTTS()` return an engine that
owns both a `CTTS5` and a `CTTSPiper` and forwards to whichever the selected
voice belongs to, the way `CTTSApi` does for SAPI 4 and 5. What needs thought
is the user interface, not the engine: the two have different scales for rate
and pitch, and the main window currently decides between them at compile time.
