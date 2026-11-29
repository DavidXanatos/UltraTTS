/*
 * Tesseract configuration for the UltraTTS build - stands in for the
 * config_auto.h that Tesseract's own CMake build generates.
 *
 * No ScrollView debugging windows, and none of the optional libraries
 * (libarchive, libcurl, libtiff). Which SIMD variants are compiled is decided
 * by the project (HAVE_AVX and the like).
 */
#ifndef CONFIG_AUTO_H
#define CONFIG_AUTO_H

#define PACKAGE_VERSION "5.5.5"
#define GRAPHICS_DISABLED 1
#define FAST_FLOAT 1

#endif
