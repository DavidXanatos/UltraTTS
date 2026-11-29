/* Stands in for the endianness.h that Leptonica's own build generates. */
#if !defined (L_BIG_ENDIAN) && !defined (L_LITTLE_ENDIAN)
# if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#  define L_BIG_ENDIAN
# else
#  define L_LITTLE_ENDIAN
# endif
#endif
