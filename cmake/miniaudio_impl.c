/*
 * The one translation unit that carries miniaudio's implementation.
 *
 * Only playback through a device is used, so everything else is compiled out.
 * miniaudio opens libpulse / libasound with dlopen at run time, which is what
 * keeps UltraTTS free of a link-time dependency on any particular sound system.
 */
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
