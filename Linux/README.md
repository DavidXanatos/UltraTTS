# UltraTTS on Linux

On Windows UltraTTS speaks through SAPI 4 and 5. On Linux it speaks through
[Piper](https://github.com/OHF-Voice/piper1-gpl), a neural text to speech
engine that runs offline on the CPU. Everything else is the same program: the
language detection, the reading queue, the tabs, the global hotkeys, reading
text off the screen.

The build produces one self-contained directory, `Bin/linux-x86_64`, that can be
copied or unpacked anywhere and needs nothing installed:

```
UltraTTS            the program
UltraTTS.ini        settings, written on first change
lib/                Qt, onnxruntime and a few small X11 libraries
plugins/            Qt plugins
espeak-ng-data/     pronunciation data for Piper
voices/             the voices you download
ocr/                languages for reading from the screen (OCR)
licenses/           licenses of the bundled software
```

Voices and settings live in that directory too, so moving it moves everything.
It only has to be writable.

## Voices

There are none to begin with. On the first start the voice manager opens
(later: the **Voices...** button, or *Options > Voice Manager*). It lists the
Piper project's voice collection - about 190 voices in some 50 languages - and
downloads the ones you pick into `voices/`. Every download is checked against
the size and checksum the catalog states. **Test** reads a sample sentence,
**Info** shows the voice's model card with its dataset and license; the voices
are licensed individually.

Quality levels: *low* and *x_low* are 16 kHz and small, *medium* is 22 kHz and
the usual choice, *high* is a bigger model that takes longer to compute and is
not necessarily nicer to listen to at high rates.

The repository field accepts any base URL that has a `voices.json` and the
voice files laid out like <https://huggingface.co/rhasspy/piper-voices>, a
mirror for instance. Voice files copied into `voices/` by hand
(`<name>.onnx` plus `<name>.onnx.json`) are picked up as well.

Japanese and some Chinese voices need dictionaries in addition to the voice:
the OpenJTalk dictionary in `openjtalk/` and the g2pW pinyin tables in `g2pw/`
next to the program. Without them these voices fail to load, with a message
saying so. Everything else works out of the box.

As on Windows, the voice used for a language is the one last chosen for it in
the voice list while reading text of that language; until one is chosen, the
first installed voice of the language is used.

## Rate

Rate and pitch are percentages: 100 is the voice as recorded, 300 is three
times as fast. They are remembered **per voice**, so German and English can
each have their own.

High rates are reached in two steps. Up to the *voice speed limit* (150% by
default, in *Options > Configuration*) the voice model itself is asked to speak
faster, which sounds natural but turns to mush if pushed too far. Beyond that
the finished audio is time-stretched, which keeps every sound intact. If fast
speech sounds slurred, lower the limit; if it sounds choppy, raise it. Moving
the rate slider while reading takes effect immediately.

## Reading selected text

The hotkeys are the ones from Windows - **F1** reads the selected text, and so
on, all configurable. Two things work differently underneath:

- **The text is taken from the X11 selection**, not copied. X11 makes selected
  text available the moment it is selected (it is what a middle click pastes),
  so nothing is sent to the application and the clipboard is left alone. This
  matters more than it would on Windows: in a terminal, Ctrl+C does not copy,
  it interrupts the running program. The Windows behaviour - send Ctrl+C, read
  the clipboard, restore it - is available as *Copy with Ctrl+C* in the options,
  for programs whose selection is not picked up. It needs `libXtst`.

- **Global hotkeys are an X11 feature.** Under X11 they just work; if a key
  combination is already taken by the desktop, the status bar says so. Under
  Wayland no application can grab keys. There, bind these commands to keys in
  the desktop's own shortcut settings instead - a second `UltraTTS` talks to
  the running one:

  ```
  UltraTTS --read        read the selected text, queued after what is being read
  UltraTTS --read-now    read the selected text now
  UltraTTS --add         append the selected text to the document
  UltraTTS --pause       pause / resume
  UltraTTS --next        skip to the next section
  UltraTTS --prev        back to the previous section
  UltraTTS --stop        stop reading
  UltraTTS --clipboard   read the clipboard
  UltraTTS --ocr         pick a piece of the screen and read the text in it
  UltraTTS --speak TEXT  read the given text
  UltraTTS --voices      open the voice manager
  UltraTTS --show        bring up the window
  ```

  UltraTTS runs through XWayland in a Wayland session, so there the selection
  is only seen for text selected in other XWayland programs; `--clipboard`
  after a normal copy works everywhere.

## Reading from the screen

For text that cannot be selected - a picture, a video, a scanned PDF:
**Win+F1** (or *Speech > Read from Screen (OCR)*, or `UltraTTS --ocr`), drag a
rectangle around the text, and it is recognized and read. The recognition is
Tesseract, built in; English and German are included, other languages are
downloaded in *Options > Configuration > Screen OCR > Languages*. Under
Wayland the desktop's own screenshot dialog does the selecting, and the key
has to be bound to `UltraTTS --ocr` in the desktop's settings. All of it is in
[Ocr.md](../Ocr.md).

## Highlighting

The sentence being read is highlighted. Piper does not report word positions
the way SAPI does; *Highlight words* in the options estimates the word from how
far into the sentence playback is, which is close but can be a word or two off.

## Settings without a checkbox

In `UltraTTS.ini`:

| Key | Default | Meaning |
|---|---|---|
| `VoicesDir` | `voices` | where voices are kept; relative paths are relative to the program |
| `Piper/SentencePause` | `200` | pause after a sentence, in ms at normal rate |
| `Piper/ParagraphPause` | `450` | pause after a paragraph |
| `Piper/LoadedVoices` | `3` | how many voices stay loaded; switching between loaded ones is instant |

## Building

Needs CMake 3.21+, a C++17 compiler, and Qt 6.5 or newer - the official
binaries from qt.io (`~/Qt/<version>/gcc_64`) if the result is to be portable,
since those are what gets bundled. Development packages: `libxcb` for the
hotkeys, and the OpenGL headers Qt's CMake files ask for
(`libxcb1-dev libgl1-mesa-dev` on Debian and Ubuntu).

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/gcc_64
cmake --build build -j
Bin/linux-x86_64/UltraTTS
```

Nothing is downloaded: the third-party code is in the repository, under
`3rdparty/` (see the README there) - libpiper, espeak-ng, open_jtalk, sonic,
miniaudio, the cld language detector, Tesseract and Leptonica for the screen
OCR, and Microsoft's prebuilt onnxruntime.
All but onnxruntime are compiled into the executable; onnxruntime ships as
`lib/libonnxruntime.so.1`. There is no link-time dependency on a sound
system - PulseAudio (which includes PipeWire) or ALSA is loaded at run time.

`-DUTTS_BUNDLE=OFF` skips copying Qt into the output directory, for quicker
turnaround while developing.

`build/synthtest` (target `synthtest`) exercises the speech path without the
GUI: text on standard input, a WAV file or the speakers on the other end.

### A build that runs on older systems

A build is tied to the glibc of the machine it was made on, and so is
everything bundled with it. The build prints the result:

```
deploy-linux: glibc floor - Qt needs 2.28, this bundle needs 2.38
```

To get down to what Qt itself needs, build in an old environment:

```sh
Linux/build-portable.sh ~/Qt/6.8.3/gcc_64
```

This builds inside AlmaLinux 8 (glibc 2.28) with the host's Qt mounted in. It
uses podman or docker if there is one; otherwise it fetches the AlmaLinux image
straight from the registry and enters it with bubblewrap (`bwrap`), which needs
neither a daemon nor root. The build root is set up once, in
`~/.cache/ultratts` (about 1 GB), and reused.

The result runs on **glibc 2.28 and newer**: Debian 10, Ubuntu 18.10, RHEL 8,
Fedora 29 and everything after them. Three things together get it there:

- Qt 6.8 is the last Qt whose official binaries are built against glibc 2.28;
  from 6.9 on they need 2.34, and the floor would rise with them.
- The compiler is `gcc-toolset-13`, which links what GCC 13 needs beyond the
  system's old libstdc++ statically - so no libstdc++ is shipped at all. A
  bundled one would shadow the system's for everything loaded into the process
  later, and break newer systems instead.
- onnxruntime's official binary needs only glibc 2.27.

The voice manager downloads over https. Qt uses the system's OpenSSL 3 for
that; where there is none it can use (the 2.28-era distributions have OpenSSL
1.1), it falls back to `curl`.

## What is where

| | |
|---|---|
| `UltraTTS/Piper/TTSPiper.*` | the speech backend: splits text into sentences, synthesizes ahead on a worker thread, reports progress |
| `UltraTTS/Piper/PiperSynth.*` | wrapper around libpiper: text in, PCM out |
| `UltraTTS/Piper/AudioPlayer.*` | playback through miniaudio, with sonic time-stretching in the playback path |
| `UltraTTS/Piper/VoiceManagerDlg.*` | the voice catalog and downloads |
| `UltraTTS/Piper/RemoteControl.*` | single instance and the command line commands |
| `UltraTTS/Ocr/` | reading from the screen: the selection, Tesseract, its language dialog |
| `UGlobalHotkey/` | global hotkeys; the Linux half talks to X11 through plain libxcb |
| `Linux/` | bundling and the portable build |

Code specific to Piper is inside `#ifdef USE_PIPER`. The Visual Studio
solution has two builds: x86 (Qt 5, SAPI 4 and 5), which does not define it and
does not compile `UltraTTS/Piper/`, and x64 (Qt 6), which is this same Piper
build for Windows - see `Win64.md` at the top of the repository.
