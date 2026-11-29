#include <QtWidgets>

#include <functional>
#include <map>
#include <string>
#include <vector>

#ifdef _WIN32
#include <qt_windows.h>
#else
// The one Windows type the platform independent headers mention.
typedef unsigned short LANGID;
#endif

//
// Where the speech comes from:
//
//   USE_SAPI    SAPI 4 and 5 - the 32-bit Windows build (SAPI 4 exists in 32 bit only)
//   USE_PIPER   Piper - Linux, and the 64-bit Windows build
//
// USE_PIPER is set by the build; without it a Windows build is a SAPI build.
// The two are kept apart from the platform checks (_WIN32, Q_OS_WIN) on
// purpose: SAPI 5 works in 64 bit as well, and could be offered next to Piper
// there by building Sapi/TTS5.cpp too and having CTTS::NewTTS() hand out an
// engine that combines the two, the way CTTSApi combines SAPI 4 and 5.
//
#if defined(_WIN32) && !defined(USE_PIPER)
#define USE_SAPI
#endif

//
// USE_SAPI5, set by the 64-bit Windows configurations next to USE_PIPER, is
// that combination: Sapi/TTS5.cpp is built as well, and the engine is CTTSMix
// (Piper/TTSMix.h) - Piper, plus the SAPI 5 voices of Windows if the user
// turns them on.
//
