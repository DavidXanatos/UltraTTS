/*
 * Leptonica configuration for the UltraTTS build.
 *
 * Leptonica is here for Tesseract only, which is handed its images as raw
 * pixels. So none of the image file formats is compiled in, and with that
 * none of the libraries they would need (zlib, libpng, libjpeg, libtiff...).
 */
#define HAVE_LIBGIF        0
#define HAVE_LIBJP2K       0
#define HAVE_LIBJPEG       0
#define HAVE_LIBPNG        0
#define HAVE_LIBTIFF       0
#define HAVE_LIBUNGIF      0
#define HAVE_LIBWEBP       0
#define HAVE_LIBWEBP_ANIM  0
#define HAVE_LIBZ          0

#ifndef _WIN32
#define HAVE_FMEMOPEN      1
#define HAVE_FSTATAT       1
#define HAVE_DIRFD         1
#endif
