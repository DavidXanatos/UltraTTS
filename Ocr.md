# Reading from the screen (OCR)

For text that cannot be selected - in a picture, a video, a game, a PDF that is
a scan. Press **Win+F1**: the screens freeze and dim, drag a rectangle around
the text, and what is recognized in it is read, queued like text fetched with
the *Copy and read* hotkey. Esc or the right mouse button cancels. The same is
in the *Speech* menu and the tray menu as *Read from Screen (OCR)*, and on the
command line of the Piper builds as `UltraTTS --ocr`.

The hotkey, like the others, can be changed in *Options > Configuration*; Qt
calls the Windows key "Meta" there.

## Engines

| Build | Engine |
|---|---|
| Windows x86 | the text recognition built into Windows |
| Windows x64 | the one of Windows, or Tesseract - *Options > Configuration > Screen OCR > Engine* |
| Linux | Tesseract (not wired into the Linux build yet, see below) |

**Windows** is `Windows.Media.Ocr`, what PowerToys' Text Extractor uses. It
exists since Windows 10 and recognizes the languages whose language packs are
installed in Windows (*Settings > Time & language*). One language per
recognition: *Automatic* is the first of the user's Windows languages that can
be recognized, or pick one in the options. On a Windows without it - 7, 8 -
the x86 build has no screen OCR and says so; the x64 build uses Tesseract
there, whatever is configured.

**Tesseract** comes with UltraTTS, from `3rdparty/`. Its languages are files,
`tessdata\<code>.traineddata` next to the program. English and German are
included; *Screen OCR > Languages > Choose...* downloads others from
Tesseract's `tessdata_fast` repository, a few megabytes each, and selects which
of the installed ones are used. All selected languages are recognized at once,
at the price of speed and certainty - select what you read, not everything.

On text as it is on a screen the Windows engine is the better and the faster
one, which is why it is the default. Tesseract is there for where Windows has
none, for languages Windows has no pack for, and for Linux.

## Settings

In `UltraTTS.ini`; all but the last two are set in the options dialog.

| Key | |
|---|---|
| `HotKey_ScreenOcr`, `UseHotKey_ScreenOcr` | the hotkey, default `Meta+F1` |
| `Ocr/Engine` | `windows` or `tesseract` |
| `Ocr/WinLanguage` | language tag for the Windows engine, `de-DE`; empty: automatic |
| `Ocr/TessLanguages` | Tesseract languages, `eng+deu`; empty: all installed |
| `Ocr/ToClipboard` | also put the recognized text on the clipboard |
| `Ocr/TessDataDir` | where the `*.traineddata` are; default `tessdata` next to the program |
| `Ocr/TessRepository` | where languages are downloaded from |

## How it is made

`UltraTTS/Ocr/`:

- `ScreenGrab` - the selection. One frameless window per screen showing a
  picture of that screen taken beforehand (`QScreen::grabWindow`); the selected
  rectangle is cut from the picture. Plain Qt.
- `Ocr` - one recognition, on a thread of its own: enlarges the image (text at
  100% scaling is too small for either engine to do well: x2 for Windows, x3
  for Tesseract), runs the engine, and puts the lines together into
  paragraphs - a line is joined to the one before when that one ran up to the
  right edge, as a wrapped line does and a list item does not.
- `OcrEngines.h`, `OcrWin.cpp`, `OcrTess.cpp` - the engines, behind an
  interface without Qt: pixels in, lines of UTF-8 text with their rectangles
  out. `OcrWin.cpp` uses WinRT through its COM interfaces and looks up the few
  WinRT functions it needs at run time, so the program has no import an older
  Windows lacks. `OcrTess.cpp` is portable.
- `OcrLangDlg` - the Tesseract language dialog. Needs Qt Network.

Tesseract is compiled in where `USE_TESSERACT` is defined: the x64
configurations. `OcrTess.cpp` and `OcrLangDlg.cpp` are excluded from the x86
build, `OcrWin.cpp` is empty outside Windows.

**Win+F1** belongs to Windows - it opens the help - and `RegisterHotKey`
refuses it. `UGlobalHotkey` therefore falls back to a low-level keyboard hook
for hotkeys with the Windows key that cannot be registered (and only for
those), see `uglobalhotkeys.cpp`.

## What the Linux build still needs

The sources are in place and `CMakeLists.txt` already compiles `Ocr.cpp` and
`ScreenGrab.cpp`, so the build is whole; without an engine the feature reports
itself as not available. To make it work:

1. **Build Tesseract and Leptonica** from `3rdparty/tesseract` and
   `3rdparty/leptonica` in `cmake/ThirdParty.cmake`. Both have their own CMake
   files (kept in the vendored trees). Leptonica needs none of its image
   libraries - Tesseract is handed raw pixels - so switch them all off, or
   compile `src/*.c` directly with `HAVE_CONFIG_H` and the include directory
   `3rdparty/vs/leptonica`, whose `config_auto.h` and `endianness.h` are
   written to work on Linux too. For Tesseract the equivalent is
   `3rdparty/vs/tesseract` (`config_auto.h`, `tesseract/version.h`); its source
   list is every `.cpp` under `src/` except `tesseract.cpp`, `svpaint.cpp` and
   the `arch/*neon*`/`*rvv*` files not matching the target, with the SIMD files
   compiled with their flags (`3rdparty/vs/tesseract.vcxproj` shows which).
2. **Define `USE_TESSERACT`** and add `UltraTTS/Ocr/OcrTess.cpp` (no
   precompiled header, no automoc - like `PiperSynth.cpp`) and
   `OcrLangDlg.cpp/.h` to the executable.
3. **Deploy `3rdparty/tessdata/*.traineddata`** to `tessdata/` next to the
   executable, and the three licenses (`vs/copy-runtime.cmd` shows which).
4. **Wayland**: `QScreen::grabWindow` returns nothing there. `CScreenGrab::Start`
   is the place for the alternative - the `org.freedesktop.portal.Screenshot`
   portal with `interactive` set lets the desktop do the selecting and returns
   a file, which can be emitted through `Grabbed` as it is. Under X11 the
   overlay should work as it does on Windows; the window flags in
   `CGrabOverlay` include `X11BypassWindowManagerHint` for it, untested.
5. The hotkey default `Meta+F1` goes through the X11 grab like the others;
   under Wayland it is `UltraTTS --ocr` bound in the desktop settings.
6. `Linux/README.md` and the hint texts for a build without an engine
   (`OptionsDlg.cpp`, `UltraTTS.cpp`: "This build has no text recognition").
