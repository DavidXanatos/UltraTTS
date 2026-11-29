//
// Tesseract, from 3rdparty/tesseract with Leptonica from 3rdparty/leptonica.
// Portable code: nothing here is specific to Windows.
//
// Compiled without the precompiled header and without Qt.
//

#include "OcrEngines.h"

#ifdef USE_TESSERACT

#include <tesseract/baseapi.h>
#include <tesseract/resultiterator.h>
#include <allheaders.h> // Leptonica

#include <memory>

namespace {

void Collect(tesseract::TessBaseAPI& Api, std::vector<SOcrLine>& Lines)
{
	std::unique_ptr<tesseract::ResultIterator> It(Api.GetIterator());
	if (!It)
		return;

	const tesseract::PageIteratorLevel Level = tesseract::RIL_TEXTLINE;
	do
	{
		std::unique_ptr<char[]> Text(It->GetUTF8Text(Level));
		if (!Text)
			continue;

		SOcrLine Line;
		Line.Text = Text.get();
		while (!Line.Text.empty() && (Line.Text.back() == '\n' || Line.Text.back() == '\r' || Line.Text.back() == ' '))
			Line.Text.pop_back();
		if (Line.Text.empty())
			continue;

		Line.Left = Line.Top = Line.Right = Line.Bottom = 0;
		It->BoundingBox(Level, &Line.Left, &Line.Top, &Line.Right, &Line.Bottom);
		Lines.push_back(Line);
	}
	while (It->Next(Level));
}

}

const char* TessOcr_Version()
{
	return tesseract::TessBaseAPI::Version();
}

bool TessOcr_Recognize(const unsigned char* pPixels, int Width, int Height, int Stride, int Dpi,
	const std::string& DataDir, const std::string& Languages, std::vector<SOcrLine>& Lines, std::string& Error)
{
	Lines.clear();

	//
	// Leptonica reports on stderr, and has things to report here that are as
	// intended: it is built without the image file formats (see
	// 3rdparty/vs/leptonica/config_auto.h), and Tesseract, which keeps each
	// line it works on as a compressed image, asks for PNG first and settles
	// for PNM. On Windows, which has no fmemopen, Leptonica writes those
	// through temporary files.
	//
	setMsgSeverity(L_SEVERITY_NONE);

	tesseract::TessBaseAPI Api;
	if (Api.Init(DataDir.c_str(), Languages.c_str(), tesseract::OEM_LSTM_ONLY) != 0)
	{
		Error = "Tesseract could not load the language data for \"" + Languages + "\" from " + DataDir;
		return false;
	}

	// Gray is all Tesseract makes of the image anyway, and this way there is
	// no question about the order of the color bytes.
	std::vector<unsigned char> Gray((size_t)Width * Height);
	for (int y = 0; y < Height; y++)
	{
		const unsigned char* pIn = pPixels + (size_t)y * Stride;
		unsigned char* pOut = &Gray[(size_t)y * Width];
		for (int x = 0; x < Width; x++, pIn += 4)
			pOut[x] = (unsigned char)((pIn[0] * 29 + pIn[1] * 150 + pIn[2] * 77) >> 8);
	}

	Api.SetImage(Gray.data(), Width, Height, 1, Width);
	Api.SetSourceResolution(Dpi);

	// Whatever is on the screen: columns, a single line, a few words. If the
	// layout analysis finds nothing in it, take it as one block of text.
	Api.SetPageSegMode(tesseract::PSM_AUTO);
	if (Api.Recognize(nullptr) == 0)
		Collect(Api, Lines);

	if (Lines.empty())
	{
		Api.SetPageSegMode(tesseract::PSM_SINGLE_BLOCK);
		if (Api.Recognize(nullptr) == 0)
			Collect(Api, Lines);
	}

	Api.End();
	return true;
}

#endif
