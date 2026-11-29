#include "stdafx.h"
#include "TTSMix.h"

#ifdef USE_SAPI5

#include "TTSPiper.h"
#include "../Sapi/TTS5.h"

const wchar_t CTTSMix::Voices_Platform[] = L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech Server\\v11.0\\Voices";
const wchar_t CTTSMix::Voices_OneCore[] = L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices";
const wchar_t CTTSMix::Voices_Speech[] = L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices";
const wchar_t CTTSMix::Voices_Cortana[] = L"HKEY_CLASSES_ROOT\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppContainer\\Storage\\microsoft.windows.cortana_cw5n1h2txyewy\\SOFTWARE\\Microsoft\\Speech_OneCore\\Isolated\\jWXZvMzcRxToSdOzNgXV_L3ZSrLDNbZuY5NZNWCCUd8\\HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices";

CTTSMix::CTTSMix()
{
	m_bSapi = false;
	m_pSapi = NULL;

	// What an engine reports is passed on only while it is the one in use: a
	// voice of the other kind may be selected while this one still winds down.
	CTTSMix* that = this;
	m_pPiper = new CTTSPiper();
	m_pPiper->SetCallBacks([that]() {
		if (!that->m_bSapi)
			that->OnStop();
	}, [that](int pos, int len, int total) {
		if (!that->m_bSapi)
			that->OnProgress(pos, len, total);
	});
}

CTTSMix::~CTTSMix()
{
	delete m_pPiper;
	delete m_pSapi;
}

CTTS5* CTTSMix::Sapi()
{
	if (!m_pSapi)
	{
		CTTSMix* that = this;
		m_pSapi = new CTTS5();
		m_pSapi->SetCallBacks([that]() {
			if (that->m_bSapi)
				that->OnStop();
		}, [that](int pos, int len, int total) {
			if (that->m_bSapi)
				that->OnProgress(pos, len, total);
		});
		m_pSapi->SetVolume(m_pPiper->GetVolume());
	}
	return m_pSapi;
}

void CTTSMix::ReportStop()
{
	CTTSMix* that = this;
	QTimer::singleShot(0, m_pPiper, [that]() { that->OnStop(); });
}

CTTS* CTTSMix::Current()
{
	if (m_bSapi && m_pSapi)
		return m_pSapi;
	return m_pPiper;
}

bool CTTSMix::Speak(const std::wstring& str, bool ProcessXML)			{ return Current()->Speak(str, ProcessXML); }
bool CTTSMix::Speak2Wave(const std::wstring& path, const std::wstring& str, bool ProcessXML) { return Current()->Speak2Wave(path, str, ProcessXML); }
bool CTTSMix::IsSpeaking()		{ return Current()->IsSpeaking(); }
void CTTSMix::Pause()			{ Current()->Pause(); }
bool CTTSMix::IsPaused()		{ return Current()->IsPaused(); }
void CTTSMix::Skip(int SkipNum)	{ Current()->Skip(SkipNum); }
void CTTSMix::Inject(const std::wstring& str) { Current()->Inject(str); }
void CTTSMix::Stop()			{ Current()->Stop(); }

void CTTSMix::SetRate(int Rate)	{ Current()->SetRate(Rate); }
int CTTSMix::GetRate()			{ return Current()->GetRate(); }
void CTTSMix::SetPitch(int Pitch) { Current()->SetPitch(Pitch); }
int CTTSMix::GetPitch()			{ return Current()->GetPitch(); }

// The one setting that means the same to both, and is kept the same in both.
void CTTSMix::SetVolume(int Volume)
{
	m_pPiper->SetVolume(Volume);
	if (m_pSapi)
		m_pSapi->SetVolume(Volume);
}

int CTTSMix::GetVolume()		{ return Current()->GetVolume(); }

int CTTSMix::GetMinRate()		{ return Current()->GetMinRate(); }
int CTTSMix::GetDefaultRate()	{ return Current()->GetDefaultRate(); }
int CTTSMix::GetMaxRate()		{ return Current()->GetMaxRate(); }

int CTTSMix::GetMinPitch()		{ return Current()->GetMinPitch(); }
int CTTSMix::GetDefaultPitch()	{ return Current()->GetDefaultPitch(); }
int CTTSMix::GetMaxPitch()		{ return Current()->GetMaxPitch(); }

int CTTSMix::GetMinVolume()		{ return Current()->GetMinVolume(); }
int CTTSMix::GetDefaultVolume()	{ return Current()->GetDefaultVolume(); }
int CTTSMix::GetMaxVolume()		{ return Current()->GetMaxVolume(); }

std::vector<SVoice*> CTTSMix::GetVoices()
{
	// Piper's first: where both have a voice for a language and none was
	// chosen, it is the first one that gets used.
	std::vector<SVoice*> list = m_pPiper->GetVoices();
	if (m_pSapi)
	{
		std::vector<SVoice*> list5 = m_pSapi->GetVoices();
		list.insert(list.end(), list5.begin(), list5.end());
	}
	return list;
}

bool CTTSMix::SelectVoice(const std::wstring& name)
{
	bool bSapi;
	if (m_pPiper->SelectVoice(name))
		bSapi = false;
	else if (m_pSapi && m_pSapi->SelectVoice(name))
		bSapi = true;
	else
		return false;

	if (bSapi != m_bSapi)
	{
		// The engine left behind falls silent. What it reports no longer
		// gets through, so that speech has ended is reported here instead -
		// later, not from within the selecting of a voice.
		CTTS* pOld = Current();
		m_bSapi = bSapi;
		if (pOld->IsSpeaking())
		{
			pOld->Stop();
			ReportStop();
		}
	}
	return true;
}

bool CTTSMix::EnumVoices(const std::wstring& regKey)
{
	if (regKey.compare(0, 5, L"HKEY_") == 0)
		return Sapi()->EnumVoices(regKey);
	return m_pPiper->EnumVoices(regKey);
}

void CTTSMix::ClearVoices()
{
	// A selected SAPI voice is gone with this, so it may not be speaking.
	if (m_bSapi && m_pSapi && m_pSapi->IsSpeaking())
	{
		m_pSapi->Stop();
		ReportStop();
	}
	m_bSapi = false;

	m_pPiper->ClearVoices();
	if (m_pSapi)
		m_pSapi->ClearVoices();
}

#endif // USE_SAPI5
