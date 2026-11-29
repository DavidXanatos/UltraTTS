/*
 * What espeak-ng's CMake build would generate from src/libespeak-ng/config.h.in,
 * for the Visual Studio build of UltraTTS: text to phonemes only, no audio
 * output, no extra synthesizers.
 */
#define HAVE_MKSTEMP 0

#define USE_ASYNC 0
#define USE_KLATT 0
#define USE_LIBPCAUDIO 0
#define USE_LIBSONIC 0
#define USE_MBROLA 0
#define USE_SPEECHPLAYER 0

#define PACKAGE_VERSION "1.52.0.1"
