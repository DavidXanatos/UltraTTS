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
| Linux | Tesseract |

**Windows** is `Windows.Media.Ocr`, what PowerToys' Text Extractor uses. It
exists since Windows 10 and recognizes the languages whose language packs are
installed in Windows (*Settings > Time & language*). One language per
recognition: *Automatic* is the first of the user's Windows languages that can
be recognized, or pick one in the options. On a Windows without it - 7, 8 -
the x86 build has no screen OCR and says so; the x64 build uses Tesseract
there, whatever is configured.

**Tesseract** comes with UltraTTS, from `3rdparty/`. Its languages are files,
`ocr\<code>.traineddata` next to the program. English and German are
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
| `Ocr/TessDataDir` | where the `*.traineddata` are; default `ocr` next to the program |
| `Ocr/TessRepository` | where languages are downloaded from |

## How it is made

`UltraTTS/Ocr/`:

- `ScreenGrab` - the selection. One frameless window per screen showing a
  picture of that screen taken beforehand (`QScreen::grabWindow`); the selected
  rectangle is cut from the picture. Plain Qt - but for a Wayland session,
  where the picture comes from the desktop's screenshot portal over D-Bus
  (`UTTS_PORTAL`, Qt DBus).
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
configurations and the Linux build. `OcrTess.cpp` and `OcrLangDlg.cpp` are
excluded from the x86 build, `OcrWin.cpp` is empty outside Windows.

**Win+F1** belongs to Windows - it opens the help - and `RegisterHotKey`
refuses it. `UGlobalHotkey` therefore falls back to a low-level keyboard hook
for hotkeys with the Windows key that cannot be registered (and only for
those), see `uglobalhotkeys.cpp`.

## Linux

The engine is Tesseract, built into the executable from the same sources as on
Windows (`cmake/ThirdParty.cmake`, targets `utts_leptonica` and
`utts_tesseract`), with English and German in `ocr/` next to the program.
There is no engine to choose in the options, only the languages.

How the piece of the screen is picked depends on the session:

- **X11**: as on Windows - the screens freeze and dim, drag the rectangle.
- **Wayland**: an application may not look at the screen there, so the desktop
  is asked for the picture through its screenshot portal
  (`org.freedesktop.portal.Screenshot`). The desktop shows its own screenshot
  dialog - select the area there - and may ask once whether UltraTTS is allowed
  to take screenshots. It needs `xdg-desktop-portal` with the backend of the
  desktop, which GNOME, KDE and the wlroots desktops all have. The picture
  file the desktop writes is deleted once it has been read.

The hotkey, `Meta+F1` by default, is an X11 grab like the others. Under
Wayland, or where the desktop keeps the key for itself, bind `UltraTTS --ocr`
to a key in the desktop's shortcut settings.

Languages are downloaded over https; where Qt finds no OpenSSL it can use,
`curl` does the download, as for the voices.

While a dialog of UltraTTS is open - the options, the voice manager - reading
from the screen is refused: the dialog would keep the selection from getting
any input.
