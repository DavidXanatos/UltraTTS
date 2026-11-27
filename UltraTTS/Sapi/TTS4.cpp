#include "stdafx.h"
#include "TTS4.h"


CTTS4::CTTS4()
{
	m_BufferLength = 0;

	if (!InitTTS())
		TerminateTTS();

	//EnumVoices();
}

CTTS4::~CTTS4() 
{
	TerminateTTS();

	ClearVoices();
}

bool CTTS4::Speak(const std::wstring& str, bool ProcessXML)
{
	qDebug() << "Speak";

	if (!m_pITTSCentral)
		return false;

	if (m_bPause)
		Stop();

	m_BufferLength = str.size();

	SDATA text;
	text.dwSize = str.size() + 1;
	text.pData = (TCHAR *)malloc(text.dwSize * sizeof(TCHAR));
	wcscpy((TCHAR*)text.pData, str.c_str());

	VOICECHARSET vcs = CHARSET_TEXT; // CHARSET_IPAPHONETIC

	HRESULT hr;
	hr = m_pITTSCentral->TextData(vcs, ProcessXML, text, m_pTestBufNotify, IID_ITTSBufNotifySink);
	free(text.pData);

	m_bStop = false;
	m_bPause = false;

	return SUCCEEDED(hr);
}

void CTTS4::Pause()
{
	qDebug() << "Pause";

	if (!m_pITTSCentral)
		return;

	if (m_bPause) {
		m_bPause = false;
		m_pITTSCentral->AudioResume();
	}
	else {
		m_bPause = true;
		m_pITTSCentral->AudioPause();
	}
}

void CTTS4::Inject(const std::wstring& str) 
{
	if(m_pITTSCentral)
		m_pITTSCentral->Inject(str.c_str());
}

void CTTS4::Stop() 
{
	qDebug() << "Stop";

	if (m_pITTSCentral)
		m_pITTSCentral->AudioReset(); // this sometimes crashes??? wtf

	bool bWasPaused = m_bPause;

	m_bStop = true;
	m_bPause = false;

	if(bWasPaused)
		OnStop();
}

void CTTS4::ShowGeneralWnd(HWND wnd)
{
	if (m_pITTSDialogs)
		m_pITTSDialogs->GeneralDlg(wnd, NULL);
}

BOOL CTTS4::InitTTS(void)
{
	HRESULT hRes;

	m_pITTSCentral = NULL;
	m_pITTSEnum = NULL;
	m_pITTSAttributes = NULL;
	m_pITTSDialogs = NULL;
	m_pILexPronounce = NULL;
	m_pTestNotify = NULL;
	m_pTestBufNotify = NULL;
	m_pIAF = NULL;
	m_guid = GUID_NULL;

	hRes = CoCreateInstance(CLSID_TTSEnumerator, NULL, CLSCTX_ALL, IID_ITTSEnum, (void**)&m_pITTSEnum);

	if (FAILED(hRes))
	{
		//MessageBox(NULL, TEXT("Error creating TTSEnumerator (CoCreateInstance)."), NULL, MB_OK);
		return FALSE;
	}

	if ((m_pTestNotify = new CTestNotify(this)) == NULL)
		MessageBox(NULL, TEXT("Error creating notify pointer."), TEXT("Warning"), MB_OK);

	if ((m_pTestBufNotify = new CTestBufNotify(this)) == NULL)
		MessageBox(NULL, TEXT("Error creating buf notify pointer."), TEXT("Warning"), MB_OK);

	return TRUE;
}

BOOL CTTS4::TerminateTTS(void)
{
	if (m_pITTSEnum) {
		m_pITTSEnum->Release();
		m_pITTSEnum = NULL;
	}
	// The current engine's interfaces are owned by its m_Engines entry.
	m_pITTSCentral = NULL;
	m_pITTSAttributes = NULL;
	m_pITTSDialogs = NULL;
	m_pILexPronounce = NULL;

	for (size_t i = 0; i < m_Engines.size(); i++)
		ReleaseEngine(m_Engines[i]);
	m_Engines.clear();

	if (m_pIAF) {
		m_pIAF->Release();
		m_pIAF = NULL;
	}

	if (m_pTestNotify) {
		delete(m_pTestNotify);
		m_pTestNotify = NULL;
	}
	if (m_pTestBufNotify) {
		delete(m_pTestBufNotify);
		m_pTestBufNotify = NULL;
	}
	return TRUE;
}

bool CTTS4::EnumVoices(const std::wstring& regKey)
{
	if (!m_pITTSEnum)
		return false;

	HRESULT hRes;
	PITTSENUM pClone1;
	TTSMODEINFO TTSModeInfo;
	DWORD dwNumTimes;
	int index = 0;

	hRes = m_pITTSEnum->Clone(&pClone1);
	if (FAILED(hRes))
	{
		MessageBox(NULL, TEXT("Couldn't clone ITTSEnum state, aborting enumeration test"), TEXT("Error"), MB_OK);
		return 0;
	}

	hRes = pClone1->Next(1, &TTSModeInfo, &dwNumTimes);
	if (dwNumTimes == 0) return FALSE;

	while (dwNumTimes) {

		std::wstring name(TTSModeInfo.szModeName);
		if (m_Voices.find(name) == m_Voices.end())
		{
			SVoice4* pVoice = new SVoice4();
			pVoice->Name = name;
			pVoice->Vendor = std::wstring(TTSModeInfo.szMfgName);
			// // Speaker = std::wstring(TTSModeInfo.szSpeaker);
			// // Product = std::wstring(TTSModeInfo.szProductName);
			if (TTSModeInfo.wAge <= 12)
				pVoice->Age = SVoice4::eChild;
			else if (TTSModeInfo.wAge > 60)
				pVoice->Age = SVoice4::eElderly;
			else 
				pVoice->Age = SVoice4::eAdult;
			pVoice->Gender = (SVoice4::EGender)TTSModeInfo.wGender;
			pVoice->LangID = TTSModeInfo.language.LanguageID;
			WCHAR strNameBuffer[LOCALE_NAME_MAX_LENGTH+1];
			//LCIDToLocaleName(pVoice->LangID, strNameBuffer, LOCALE_NAME_MAX_LENGTH, 0);
			GetLocaleInfoW(MAKELCID(pVoice->LangID, SORT_DEFAULT), LOCALE_SENGLANGUAGE, strNameBuffer, LOCALE_NAME_MAX_LENGTH);
			pVoice->Lang = strNameBuffer;
			pVoice->Sapi4 = true;
			// // Style = std::wstring(TTSModeInfo.szStyle);
			pVoice->guid = TTSModeInfo.gModeID;
		
			m_Voices[name] = pVoice;
		}

		hRes = pClone1->Next(1, &TTSModeInfo, &dwNumTimes);
	}

	pClone1->Release();
	pClone1 = NULL;
	return TRUE;
}

std::vector<SVoice*> CTTS4::GetVoices()
{
	std::vector<SVoice*> list;
	for (std::map<std::wstring, SVoice4*>::iterator I = m_Voices.begin(); I != m_Voices.end(); ++I)
		list.push_back(I->second);
	return list;
}

bool CTTS4::SelectVoice(const std::wstring& name)
{
	for (std::map<std::wstring, SVoice4*>::iterator I = m_Voices.begin(); I != m_Voices.end(); ++I)
	{
		if (I->second->Name == name)
			return VoiceChange(I->second);
	}
	return false;
}

void CTTS4::ClearVoices()
{
	for (std::map<std::wstring, SVoice4*>::iterator I = m_Voices.begin(); I != m_Voices.end(); ++I)
	{
		delete I->second;
	}
	m_Voices.clear();
}

CTTS4::SEngine4* CTTS4::CreateEngine(const GUID& guid, PIAUDIOFILE dev)
{
	HRESULT hRes;
	IUnknown* pAudio = dev;

	if (!pAudio)
	{
		PIAUDIOMULTIMEDIADEVICE pIMMD = NULL;
		hRes = CoCreateInstance(CLSID_MMAudioDest, NULL, CLSCTX_ALL, IID_IAudioMultiMediaDevice, (void**)&pIMMD);
		if (FAILED(hRes))
		{
			MessageBox(NULL, TEXT("Error creating AudioDest Object(CoCreateInstance)."), NULL, MB_OK);
			return NULL;
		}
		pIMMD->DeviceNumSet(0XFFFFFFFF);
		pAudio = pIMMD;
	}
	else
		pAudio->AddRef();

	// keep our own reference, the engine gets one of its own
	pAudio->AddRef();

	PITTSCENTRAL pCentral = NULL;
	hRes = m_pITTSEnum->Select(guid, &pCentral, pAudio);
	if (FAILED(hRes) || !pCentral)
	{
		// the two references taken above
		pAudio->Release();
		pAudio->Release();
		return NULL;
	}

	SEngine4* pEngine = new SEngine4();
	pEngine->guid = guid;
	pEngine->bToFile = dev != NULL;
	pEngine->pCentral = pCentral;
	pEngine->pAttributes = NULL;
	pEngine->pDialogs = NULL;
	pEngine->pLexPronounce = NULL;
	pEngine->pAudio = pAudio;
	pEngine->dwRegKey = 0xFFFFFFFF;

	pCentral->QueryInterface(IID_ITTSAttributes, (void**)&pEngine->pAttributes);
	pCentral->QueryInterface(IID_ITTSDialogs, (void**)&pEngine->pDialogs);
	pCentral->QueryInterface(IID_ILexPronounce, (void**)&pEngine->pLexPronounce);

	pCentral->Register((void*)m_pTestNotify, IID_ITTSNotifySink, &pEngine->dwRegKey);

	m_Engines.push_back(pEngine);
	return pEngine;
}

void CTTS4::ReleaseEngine(SEngine4* pEngine)
{
	if (pEngine->pAttributes)
		pEngine->pAttributes->Release();
	if (pEngine->pDialogs)
		pEngine->pDialogs->Release();
	if (pEngine->pLexPronounce)
		pEngine->pLexPronounce->Release();
	if (pEngine->pCentral) {
		pEngine->pCentral->UnRegister(pEngine->dwRegKey);
		pEngine->pCentral->Release();
	}
	// only our own reference, the engine releases its own one
	if (pEngine->pAudio)
		pEngine->pAudio->Release();
	delete pEngine;
}

bool CTTS4::VoiceChange(SVoice4* pVoice, PIAUDIOFILE dev)
{
	if (!m_pITTSEnum)
		return false;

	HRESULT hRes;

	if (!dev && pVoice && m_pITTSCentral && m_guid == pVoice->guid)
		return true;

	GUID guid = pVoice ? pVoice->guid : m_guid;

	// reuse the engine already created for this voice, output to file always gets a new one
	SEngine4* pEngine = NULL;
	if (!dev) {
		for (size_t i = 0; i < m_Engines.size() && !pEngine; i++) {
			if (!m_Engines[i]->bToFile && m_Engines[i]->guid == guid)
				pEngine = m_Engines[i];
		}
	}
	if (!pEngine)
		pEngine = CreateEngine(guid, dev);
	if (!pEngine)
		return false;

	// the previous engine stays alive, make sure it does not keep talking
	if (m_pITTSCentral && m_pITTSCentral != pEngine->pCentral)
		m_pITTSCentral->AudioReset();

	m_pITTSCentral = pEngine->pCentral;
	m_pITTSAttributes = pEngine->pAttributes;
	m_pITTSDialogs = pEngine->pDialogs;
	m_pILexPronounce = pEngine->pLexPronounce;

	if(pVoice)
		m_guid = pVoice->guid;

	if (!m_pITTSAttributes)
		return true;

	WORD wMin, wMax, wNor;

	m_pITTSAttributes->PitchSet(TTSATTR_MINPITCH);
	m_pITTSAttributes->PitchGet(&wMin);
	m_MinPitch = wMin;

	m_pITTSAttributes->PitchSet(TTSATTR_MAXPITCH);
	m_pITTSAttributes->PitchGet(&wMax);
	m_MaxPitch = wMax;

	DWORD dwMin, dwMax, dwNor;

	m_pITTSAttributes->SpeedSet(TTSATTR_MINSPEED);
	m_pITTSAttributes->SpeedGet(&dwMin);
	m_MinRate = dwMin;

	m_pITTSAttributes->SpeedSet(TTSATTR_MAXSPEED);
	m_pITTSAttributes->SpeedGet(&dwMax);
	m_MaxRate = dwMax;

	m_MinVolume = 0;
	m_MaxVolume = 100;


	// Reset the voice
	m_pITTSCentral->Inject(L"\\rst\\");

	hRes = m_pITTSAttributes->PitchGet(&wNor);
	if (hRes == S_OK)
		m_DefaultPitch = wNor;

	hRes = m_pITTSAttributes->SpeedGet(&dwNor);
	if (hRes == S_OK)
		m_DefaultRate = dwNor;

	hRes = m_pITTSAttributes->VolumeGet(&dwNor);
	dwNor &= 0xffff;
	dwNor /= 655;
	if (hRes == S_OK)
		m_DefaultVolume = dwNor;
	
	// get the gender
	//TTSMODEINFO tm;
	//m_pITTSCentral->ModeGet(&tm);
	//PaintGender(tm.wGender == GENDER_MALE);
	return TRUE;
}

void CTTS4::SetRate(int Rate)
{
	if(m_pITTSAttributes)
		m_pITTSAttributes->SpeedSet(Rate);
}

int CTTS4::GetRate()
{
	DWORD speed = 0;
	if (m_pITTSAttributes)
		m_pITTSAttributes->SpeedGet(&speed);
	return speed;
}

void CTTS4::SetPitch(int Pitch)
{
	if(m_pITTSAttributes)
		m_pITTSAttributes->PitchSet(Pitch);
}

int CTTS4::GetPitch()
{
	WORD pitch = 0;
	if (m_pITTSAttributes)
		m_pITTSAttributes->PitchGet(&pitch);
	return pitch;
}

void CTTS4::SetVolume(int Volume)
{
	DWORD dwVolume = 0xffff * Volume / 100;
	dwVolume |= dwVolume << 16;
	if(m_pITTSAttributes)
		m_pITTSAttributes->VolumeSet(dwVolume);
}

int CTTS4::GetVolume()
{
	DWORD volume = 0;
	if (m_pITTSAttributes)
		m_pITTSAttributes->VolumeGet(&volume);
	volume &= 0xffff;
	volume /= 655;
	return volume;
}

bool CTTS4::Speak2Wave(const std::wstring& path, const std::wstring& str, bool ProcessXML)
{
	HRESULT hRes;

	hRes = CoCreateInstance(CLSID_AudioDestFile, NULL, CLSCTX_ALL, IID_IAudioFile, (void**)&m_pIAF);

	VoiceChange(NULL, m_pIAF);

	m_pIAF->RealTimeSet(0xFFFFFFFF);

	m_pIAF->Set(path.c_str(), 1);

	bool bRet = Speak(str, ProcessXML);

	BOOL fGotMessage;
	MSG msg;
	while ((fGotMessage = GetMessage(&msg, (HWND)NULL, 0, 0)) != 0 && fGotMessage != -1 && !m_bStop) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	m_pIAF->Flush();

	m_pIAF->Release();
	m_pIAF = NULL;

	// reset to default outpit
	VoiceChange(NULL, NULL);

	return bRet;
}

/*************************************************************************
CTestNotify - Notification object.
*/
CTestNotify::CTestNotify(CTTS4 *pImpl)
{
	m_pImpl = pImpl;
}

CTestNotify::~CTestNotify(void)
{
	// this space intentionally left blank
}

STDMETHODIMP CTestNotify::QueryInterface(REFIID riid, LPVOID *ppv)
{
	*ppv = NULL;

	/* always return our IUnknown for IID_IUnknown */
	if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITTSNotifySink))
	{
		*ppv = (LPVOID)this;
		return S_OK;
	}

	// otherwise, cant find
	return ResultFromScode(E_NOINTERFACE);
}

STDMETHODIMP_(ULONG) CTestNotify::AddRef(void)
{
	// normally this increases a reference count, but this object
	// is going to be freed as soon as the app is freed, so it doesn't
	// matter
	return 1;
}

STDMETHODIMP_(ULONG) CTestNotify::Release(void)
{
	// normally this releases a reference count, but this object
	// is going to be freed when the application is freed so it doesnt
	// matter
	return 1;
}

STDMETHODIMP CTestNotify::AttribChanged(DWORD dwAttribID)
{
	//m_pImpl->UpdateSliders(); // todo
	return NOERROR;
}

STDMETHODIMP CTestNotify::AudioStart(QWORD qTimeStamp)
{
	return NOERROR;
}

STDMETHODIMP CTestNotify::AudioStop(QWORD qTimeStamp)
{
	if (!m_pImpl->m_bPause) {
		m_pImpl->m_bStop = true;
		m_pImpl->OnStop();
	}
	return NOERROR;
}

STDMETHODIMP CTestNotify::Visual(QWORD qTimeStamp, WCHAR cIPAPhoneme, WCHAR cEnginePhoneme, DWORD dwHints, PTTSMOUTH pTTSMouth)
{
	if (!pTTSMouth)
		return NOERROR;

	/*HRESULT ret = m_pImpl->m_pITTSCentral->PosnGet(&qTimeStamp);
	qDebug() << ret;*/

	/*RECT r;
	HWND hWndMouth;
	hWndMouth = ::GetDlgItem(m_pCTTSAPPDlg->m_hWnd, IDC_MOUTHBOX);
	HDC hdc = GetDC(hWndMouth);
	::GetClientRect(hWndMouth, &r);
	PaintToDC(hdc, &r, pTTSMouth);

	ReleaseDC(hWndMouth, hdc);*/

	return NOERROR;
}

/*************************************************************************
CTestBufNotify - Notification object.
*/
CTestBufNotify::CTestBufNotify(CTTS4 *pImpl)
{
	m_pImpl = pImpl;
}

CTestBufNotify::~CTestBufNotify(void)
{
	// this space intentionally left blank
}

STDMETHODIMP CTestBufNotify::QueryInterface(REFIID riid, LPVOID *ppv)
{
	*ppv = NULL;

	/* always return our IUnknown for IID_IUnknown */
	if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITTSBufNotifySink))
	{
		*ppv = (LPVOID)this;
		return S_OK;
	}

	// otherwise, cant find
	return ResultFromScode(E_NOINTERFACE);
}

STDMETHODIMP_(ULONG) CTestBufNotify::AddRef(void)
{
	// normally this increases a reference count, but this object
	// is going to be freed as soon as the app is freed, so it doesn't
	// matter
	return 1;
}

STDMETHODIMP_(ULONG) CTestBufNotify::Release(void)
{
	// normally this releases a reference count, but this object
	// is going to be freed when the application is freed so it doesnt
	// matter
	return 1;
}

STDMETHODIMP CTestBufNotify::BookMark(QWORD qTimeStamp, DWORD dwMarkNum)
{
	return NOERROR;
}

STDMETHODIMP CTestBufNotify::TextDataDone(QWORD qTimeStamp, DWORD dwFlags)
{
	return NOERROR;
}

STDMETHODIMP CTestBufNotify::TextDataStarted(QWORD qTimeStamp)
{
	return NOERROR;
}

STDMETHODIMP CTestBufNotify::WordPosition(QWORD qTimeStamp, DWORD dwByteOffset)
{
	m_pImpl->OnProgress(dwByteOffset / sizeof(wchar_t), 0, m_pImpl->m_BufferLength);
	return NOERROR;
}

