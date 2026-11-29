#pragma once

//
// The OCR engines, behind an interface without Qt and without the engines'
// own headers - their implementations are compiled without the precompiled
// header, each with the headers it needs:
//
//   OcrWin.cpp    Windows.Media.Ocr, the OCR built into Windows 10 and newer
//   OcrTess.cpp   Tesseract (USE_TESSERACT), from 3rdparty/
//
// An image goes in as 32 bit pixels in B,G,R,x order - what QImage calls
// Format_RGB32 on a little endian machine. Text comes back line by line, as
// UTF-8, with where each line is in the image; putting the lines together
// into paragraphs is done by the caller, the same way for both engines.
//

#include <string>
#include <utility>
#include <vector>

struct SOcrLine
{
	std::string Text;	// UTF-8
	int Left, Top, Right, Bottom;
};

#ifdef _WIN32

// Whether Windows has an OCR engine at all (Windows 10 and newer) and at
// least one language for it.
bool WinOcr_Available();

// The languages Windows can recognize: tag ("en-US") and name to display, both
// UTF-8. Which these are depends on the language packs installed in Windows.
std::vector<std::pair<std::string, std::string> > WinOcr_Languages();

// The largest width or height the engine accepts.
int WinOcr_MaxDimension();

// Language is a tag as listed by WinOcr_Languages, or empty for what Windows
// picks from the user's languages.
bool WinOcr_Recognize(const unsigned char* pPixels, int Width, int Height, int Stride,
	const std::string& Language, std::vector<SOcrLine>& Lines, std::string& Error);

#endif

#ifdef USE_TESSERACT

// DataDir is the directory with the *.traineddata files, Languages what
// Tesseract calls them, joined with "+": "eng+deu". Dpi is the resolution the
// image is to be taken as having.
bool TessOcr_Recognize(const unsigned char* pPixels, int Width, int Height, int Stride, int Dpi,
	const std::string& DataDir, const std::string& Languages, std::vector<SOcrLine>& Lines, std::string& Error);

const char* TessOcr_Version();

#endif
