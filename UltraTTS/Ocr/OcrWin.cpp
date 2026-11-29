//
// The OCR built into Windows: Windows.Media.Ocr, what PowerToys' Text Extractor
// uses as well. Windows 10 and newer; the languages are those of the language
// packs installed in Windows.
//
// It is a WinRT API, used here through its plain COM interfaces, and with the
// handful of WinRT functions needed looked up at run time instead of linked.
// That way the program has no import an older Windows cannot satisfy: there it
// starts as always and simply reports this engine as not available.
//
// Compiled without the precompiled header and without Qt.
//

#include "OcrEngines.h"

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <wrl/client.h>
#include <windows.foundation.h>
#include <windows.foundation.collections.h>
#include <windows.globalization.h>
#include <windows.graphics.imaging.h>
#include <windows.media.ocr.h>
#include <MemoryBuffer.h>

#include <algorithm>
#include <cstring>

using Microsoft::WRL::ComPtr;
using namespace ABI::Windows::Foundation;
using namespace ABI::Windows::Foundation::Collections;
using namespace ABI::Windows::Globalization;
using namespace ABI::Windows::Graphics::Imaging;
using namespace ABI::Windows::Media::Ocr;

namespace {

//
// combase.dll came with Windows 8. Looked up by hand so that its absence is a
// result, not a failure to start.
//
struct SWinRT
{
	HRESULT (WINAPI *pRoInitialize)(RO_INIT_TYPE);
	void    (WINAPI *pRoUninitialize)();
	HRESULT (WINAPI *pRoGetActivationFactory)(HSTRING, REFIID, void**);
	HRESULT (WINAPI *pWindowsCreateString)(PCNZWCH, UINT32, HSTRING*);
	HRESULT (WINAPI *pWindowsDeleteString)(HSTRING);
	PCWSTR  (WINAPI *pWindowsGetStringRawBuffer)(HSTRING, UINT32*);
	bool bLoaded;

	SWinRT()
	{
		bLoaded = false;
		HMODULE hLib = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
		if (!hLib)
			return;
#define UTTS_GET(Name) (*(FARPROC*)&p##Name = GetProcAddress(hLib, #Name)) != NULL
		bLoaded = UTTS_GET(RoInitialize) && UTTS_GET(RoUninitialize) && UTTS_GET(RoGetActivationFactory)
			&& UTTS_GET(WindowsCreateString) && UTTS_GET(WindowsDeleteString) && UTTS_GET(WindowsGetStringRawBuffer);
#undef UTTS_GET
	}
};

SWinRT& WinRT()
{
	static SWinRT Instance;
	return Instance;
}

std::string ToUtf8(const wchar_t* pStr, int Len)
{
	if (Len <= 0)
		return std::string();
	int Size = WideCharToMultiByte(CP_UTF8, 0, pStr, Len, NULL, 0, NULL, NULL);
	std::string Out(Size, '\0');
	WideCharToMultiByte(CP_UTF8, 0, pStr, Len, &Out[0], Size, NULL, NULL);
	return Out;
}

std::wstring FromUtf8(const std::string& Str)
{
	if (Str.empty())
		return std::wstring();
	int Size = MultiByteToWideChar(CP_UTF8, 0, Str.c_str(), (int)Str.size(), NULL, 0);
	std::wstring Out(Size, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, Str.c_str(), (int)Str.size(), &Out[0], Size);
	return Out;
}

class CHString
{
public:
	CHString() : m_h(NULL) {}
	explicit CHString(const std::wstring& Str) : m_h(NULL) { WinRT().pWindowsCreateString(Str.c_str(), (UINT32)Str.size(), &m_h); }
	~CHString() { if (m_h) WinRT().pWindowsDeleteString(m_h); }

	HSTRING Get() const { return m_h; }
	HSTRING* Put() { return &m_h; }

	std::string Utf8() const
	{
		UINT32 Len = 0;
		PCWSTR pStr = WinRT().pWindowsGetStringRawBuffer(m_h, &Len);
		return ToUtf8(pStr, (int)Len);
	}

private:
	CHString(const CHString&);
	CHString& operator=(const CHString&);

	HSTRING m_h;
};

// WinRT for the calling thread, for as long as this lives. A thread that is
// already initialized differently is fine too: then it is just left alone.
class CApartment
{
public:
	CApartment() { m_bInit = WinRT().bLoaded && SUCCEEDED(WinRT().pRoInitialize(RO_INIT_MULTITHREADED)); }
	~CApartment() { if (m_bInit) WinRT().pRoUninitialize(); }
private:
	bool m_bInit;
};

template <class T>
HRESULT GetFactory(const wchar_t* pClass, ComPtr<T>& Factory)
{
	CHString Class((std::wstring(pClass)));
	return WinRT().pRoGetActivationFactory(Class.Get(), __uuidof(T), (void**)Factory.ReleaseAndGetAddressOf());
}

// The calls here are made from a worker thread, which may as well wait.
template <class TOperation>
HRESULT WaitFor(TOperation* pOperation)
{
	ComPtr<IAsyncInfo> Info;
	HRESULT hr = pOperation->QueryInterface(__uuidof(IAsyncInfo), (void**)Info.GetAddressOf());
	if (FAILED(hr))
		return hr;

	AsyncStatus Status = AsyncStatus::Started;
	for (int i = 0; i < 6000; i++) // a minute
	{
		hr = Info->get_Status(&Status);
		if (FAILED(hr))
			return hr;
		if (Status != AsyncStatus::Started)
			break;
		Sleep(10);
	}

	if (Status == AsyncStatus::Completed)
		return S_OK;
	if (Status == AsyncStatus::Started)
	{
		Info->Cancel();
		return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
	}
	HRESULT Error = E_FAIL;
	Info->get_ErrorCode(&Error);
	return FAILED(Error) ? Error : E_FAIL;
}

std::string ErrorText(const char* pWhat, HRESULT hr)
{
	char Buffer[160];
	wsprintfA(Buffer, "%s (0x%08X)", pWhat, (unsigned int)hr);
	return Buffer;
}

HRESULT GetLanguages(ComPtr<IOcrEngineStatics>& Statics, ComPtr<IVectorView<Language*> >& Languages, unsigned int& Count)
{
	Count = 0;
	HRESULT hr = GetFactory(RuntimeClass_Windows_Media_Ocr_OcrEngine, Statics);
	if (FAILED(hr))
		return hr;
	hr = Statics->get_AvailableRecognizerLanguages(Languages.ReleaseAndGetAddressOf());
	if (FAILED(hr))
		return hr;
	return Languages->get_Size(&Count);
}

}

bool WinOcr_Available()
{
	if (!WinRT().bLoaded)
		return false;

	CApartment Apartment;
	ComPtr<IOcrEngineStatics> Statics;
	ComPtr<IVectorView<Language*> > Languages;
	unsigned int Count = 0;
	return SUCCEEDED(GetLanguages(Statics, Languages, Count)) && Count > 0;
}

std::vector<std::pair<std::string, std::string> > WinOcr_Languages()
{
	std::vector<std::pair<std::string, std::string> > List;
	if (!WinRT().bLoaded)
		return List;

	CApartment Apartment;
	ComPtr<IOcrEngineStatics> Statics;
	ComPtr<IVectorView<Language*> > Languages;
	unsigned int Count = 0;
	if (FAILED(GetLanguages(Statics, Languages, Count)))
		return List;

	for (unsigned int i = 0; i < Count; i++)
	{
		ComPtr<ILanguage> Language;
		if (FAILED(Languages->GetAt(i, Language.GetAddressOf())) || !Language)
			continue;
		CHString Tag, Name;
		if (FAILED(Language->get_LanguageTag(Tag.Put())))
			continue;
		Language->get_DisplayName(Name.Put());
		List.push_back(std::make_pair(Tag.Utf8(), Name.Utf8()));
	}
	return List;
}

int WinOcr_MaxDimension()
{
	if (!WinRT().bLoaded)
		return 0;

	CApartment Apartment;
	ComPtr<IOcrEngineStatics> Statics;
	UINT32 Max = 0;
	if (FAILED(GetFactory(RuntimeClass_Windows_Media_Ocr_OcrEngine, Statics)) || FAILED(Statics->get_MaxImageDimension(&Max)))
		return 0;
	return (int)Max;
}

bool WinOcr_Recognize(const unsigned char* pPixels, int Width, int Height, int Stride,
	const std::string& Language, std::vector<SOcrLine>& Lines, std::string& Error)
{
	Lines.clear();

	if (!WinRT().bLoaded)
	{
		Error = "This version of Windows has no text recognition";
		return false;
	}

	CApartment Apartment;
	HRESULT hr;

	//
	// The engine, for the language asked for
	//
	ComPtr<IOcrEngineStatics> Statics;
	hr = GetFactory(RuntimeClass_Windows_Media_Ocr_OcrEngine, Statics);
	if (FAILED(hr))
	{
		Error = ErrorText("The text recognition of Windows is not available", hr);
		return false;
	}

	ComPtr<IOcrEngine> Engine;
	if (!Language.empty())
	{
		ComPtr<ILanguageFactory> LanguageFactory;
		ComPtr<ILanguage> Lang;
		CHString Tag(FromUtf8(Language));
		if (SUCCEEDED(GetFactory(RuntimeClass_Windows_Globalization_Language, LanguageFactory))
		 && SUCCEEDED(LanguageFactory->CreateLanguage(Tag.Get(), Lang.GetAddressOf())) && Lang)
			Statics->TryCreateFromLanguage(Lang.Get(), Engine.GetAddressOf());
	}
	if (!Engine)
		Statics->TryCreateFromUserProfileLanguages(Engine.GetAddressOf());
	if (!Engine)
	{
		// None of the user's languages can be recognized: any that can, then.
		ComPtr<IVectorView<ABI::Windows::Globalization::Language*> > Languages;
		ComPtr<ILanguage> Lang;
		unsigned int Count = 0;
		if (SUCCEEDED(Statics->get_AvailableRecognizerLanguages(Languages.GetAddressOf())) && SUCCEEDED(Languages->get_Size(&Count))
		 && Count > 0 && SUCCEEDED(Languages->GetAt(0, Lang.GetAddressOf())) && Lang)
			Statics->TryCreateFromLanguage(Lang.Get(), Engine.GetAddressOf());
	}
	if (!Engine)
	{
		Error = "Windows has no text recognition language installed. They come with the language packs: "
			"Settings > Time & language > Language & region.";
		return false;
	}

	//
	// The image, as a SoftwareBitmap
	//
	ComPtr<ISoftwareBitmapFactory> BitmapFactory;
	ComPtr<ISoftwareBitmap> Bitmap;
	hr = GetFactory(RuntimeClass_Windows_Graphics_Imaging_SoftwareBitmap, BitmapFactory);
	if (SUCCEEDED(hr))
		hr = BitmapFactory->Create(BitmapPixelFormat_Bgra8, Width, Height, Bitmap.GetAddressOf());
	if (FAILED(hr))
	{
		Error = ErrorText("Could not create the image for text recognition", hr);
		return false;
	}

	{
		ComPtr<IBitmapBuffer> Buffer;
		ComPtr<IMemoryBuffer> Memory;
		ComPtr<IMemoryBufferReference> Reference;
		ComPtr<Windows::Foundation::IMemoryBufferByteAccess> Access;
		BitmapPlaneDescription Plane = {};
		BYTE* pData = NULL;
		UINT32 Capacity = 0;

		hr = Bitmap->LockBuffer(BitmapBufferAccessMode_Write, Buffer.GetAddressOf());
		if (SUCCEEDED(hr)) hr = Buffer->GetPlaneDescription(0, &Plane);
		if (SUCCEEDED(hr)) hr = Buffer.As(&Memory);
		if (SUCCEEDED(hr)) hr = Memory->CreateReference(Reference.GetAddressOf());
		if (SUCCEEDED(hr)) hr = Reference.As(&Access);
		if (SUCCEEDED(hr)) hr = Access->GetBuffer(&pData, &Capacity);
		if (SUCCEEDED(hr))
		{
			int RowBytes = std::min(Width * 4, (int)Plane.Stride);
			for (int y = 0; y < Height && y < Plane.Height; y++)
			{
				size_t Offset = (size_t)Plane.StartIndex + (size_t)y * Plane.Stride;
				if (Offset + RowBytes > Capacity)
					break;
				BYTE* pRow = pData + Offset;
				memcpy(pRow, pPixels + (size_t)y * Stride, RowBytes);
				for (int x = 3; x < RowBytes; x += 4)
					pRow[x] = 0xFF; // opaque, whatever the fourth byte was
			}
		}

		// The bitmap cannot be used while it is locked.
		ComPtr<IClosable> Closable;
		Access.Reset();
		if (Reference && SUCCEEDED(Reference.As(&Closable)))
			Closable->Close();
		Closable.Reset();
		Reference.Reset();
		Memory.Reset();
		if (Buffer && SUCCEEDED(Buffer.As(&Closable)))
			Closable->Close();

		if (FAILED(hr))
		{
			Error = ErrorText("Could not fill the image for text recognition", hr);
			return false;
		}
	}

	//
	// Recognize
	//
	ComPtr<IAsyncOperation<OcrResult*> > Operation;
	ComPtr<IOcrResult> Result;
	hr = Engine->RecognizeAsync(Bitmap.Get(), Operation.GetAddressOf());
	if (SUCCEEDED(hr)) hr = WaitFor(Operation.Get());
	if (SUCCEEDED(hr)) hr = Operation->GetResults(Result.GetAddressOf());
	if (FAILED(hr) || !Result)
	{
		Error = ErrorText("Text recognition failed", hr);
		return false;
	}

	ComPtr<IVectorView<OcrLine*> > ResultLines;
	unsigned int LineCount = 0;
	if (FAILED(Result->get_Lines(ResultLines.GetAddressOf())) || FAILED(ResultLines->get_Size(&LineCount)))
		return true; // nothing found

	for (unsigned int i = 0; i < LineCount; i++)
	{
		ComPtr<IOcrLine> ResultLine;
		if (FAILED(ResultLines->GetAt(i, ResultLine.GetAddressOf())) || !ResultLine)
			continue;

		CHString Text;
		if (FAILED(ResultLine->get_Text(Text.Put())))
			continue;

		SOcrLine Line;
		Line.Text = Text.Utf8();
		Line.Left = Line.Top = Line.Right = Line.Bottom = 0;

		// A line has no rectangle of its own, its words have.
		ComPtr<IVectorView<OcrWord*> > Words;
		unsigned int WordCount = 0;
		if (SUCCEEDED(ResultLine->get_Words(Words.GetAddressOf())) && SUCCEEDED(Words->get_Size(&WordCount)))
		{
			bool bFirst = true;
			for (unsigned int j = 0; j < WordCount; j++)
			{
				ComPtr<IOcrWord> Word;
				Rect Box = {};
				if (FAILED(Words->GetAt(j, Word.GetAddressOf())) || !Word || FAILED(Word->get_BoundingRect(&Box)))
					continue;
				int Left = (int)Box.X, Top = (int)Box.Y, Right = (int)(Box.X + Box.Width), Bottom = (int)(Box.Y + Box.Height);
				if (bFirst)
				{
					Line.Left = Left; Line.Top = Top; Line.Right = Right; Line.Bottom = Bottom;
					bFirst = false;
				}
				else
				{
					Line.Left = std::min(Line.Left, Left);
					Line.Top = std::min(Line.Top, Top);
					Line.Right = std::max(Line.Right, Right);
					Line.Bottom = std::max(Line.Bottom, Bottom);
				}
			}
		}

		if (!Line.Text.empty())
			Lines.push_back(Line);
	}

	return true;
}

#endif
