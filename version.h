#pragma once

//
// The one place the version is written down. The program (about box), the
// version resources of UltraTTS.exe and UGlobalHotkey.dll, and the Linux build
// (CMakeLists.txt reads the numbers from here) all take it from this file.
//

#define VERSION_MJR		2
#define VERSION_MIN 	0
#define VERSION_REV 	0
#define VERSION_UPD 	0

#ifndef STR
#define STR2(X) #X
#define STR(X) STR2(X)
#endif

#if VERSION_UPD > 0
  #define VERSION_BIN VERSION_MJR,VERSION_MIN,VERSION_REV,VERSION_UPD
  #define VERSION_STR STR(VERSION_MJR.VERSION_MIN.VERSION_REV.VERSION_UPD)
#else
  #define VERSION_BIN VERSION_MJR,VERSION_MIN,VERSION_REV
  #define VERSION_STR STR(VERSION_MJR.VERSION_MIN.VERSION_REV)
#endif

#define MY_PRODUCT_NAME_STRING  "UltraTTS"
#define MY_COMPANY_NAME_STRING  "xanasoft.com"
#define MY_COPYRIGHT_STRING     "Copyright (C) 2019-2026 by David Xanatos (xanasoft.com)"
