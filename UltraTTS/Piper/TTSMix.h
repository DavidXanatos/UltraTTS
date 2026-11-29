#pragma once

#include "../Sapi/TTS.h"

#ifdef USE_SAPI5

class CTTSPiper;
class CTTS5;

//
// Piper, with the SAPI 5 voices installed in Windows next to it - the 64-bit
// Windows build. SAPI 5 exists in 64 bit; SAPI 4, the reason the other Windows
// build is a 32-bit one, does not.
//
// The SAPI voices are an option, off by default (Sapi5/Enabled): SAPI is not
// touched until voices are asked of it. With the option off this class is
// CTTSPiper and nothing more.
//
// It works the way CTTSApi does for SAPI 4 and 5: both engines exist side by
// side, and everything is forwarded to the one the selected voice belongs to.
// The two differ in what their numbers mean - Piper's rate is a percentage of
// the voice's natural pace, SAPI's a step from -10 to 10, and SAPI 5 has no
// pitch - so whoever shows these has to ask for the ranges again after a voice
// was selected, and IsSapi() tells which kind the current one is.
//
class CTTSMix : public CTTS
{
public:
	CTTSMix();
	~CTTSMix();

	// The stores SAPI voices are registered in, see CTTSApi.
	static const wchar_t Voices_Platform[];
	static const wchar_t Voices_OneCore[];
	static const wchar_t Voices_Speech[];
	static const wchar_t Voices_Cortana[];

	// Always there, for what is Piper's alone: its settings, its errors.
	CTTSPiper*			Piper() { return m_pPiper; }

	// Whether the selected voice is a SAPI one.
	bool				IsSapi() const { return m_bSapi; }

	virtual bool		Speak(const std::wstring& str, bool ProcessXML = false);
	virtual bool		Speak2Wave(const std::wstring& path, const std::wstring& str, bool ProcessXML = false);
	virtual bool		IsSpeaking();
	virtual void		Pause();
	virtual bool		IsPaused();
	virtual void		Skip(int SkipNum);
	virtual void		Inject(const std::wstring& str);
	virtual void		Stop();

	virtual void		SetRate(int Rate);
	virtual int			GetRate();
	virtual void		SetPitch(int Pitch);
	virtual int			GetPitch();
	virtual void		SetVolume(int Volume);
	virtual int			GetVolume();

	virtual int			GetMinRate();
	virtual int			GetDefaultRate();
	virtual int			GetMaxRate();

	virtual int			GetMinPitch();
	virtual int			GetDefaultPitch();
	virtual int			GetMaxPitch();

	virtual int			GetMinVolume();
	virtual int			GetDefaultVolume();
	virtual int			GetMaxVolume();

	virtual std::vector<SVoice*> GetVoices();
	virtual bool		SelectVoice(const std::wstring& name);

	// A registry key (HKEY_...) enumerates the SAPI voices registered there,
	// anything else is a directory of Piper voices.
	virtual bool		EnumVoices(const std::wstring& regKey = L"");
	virtual void		ClearVoices();

protected:
	CTTS*				Current();
	void				ReportStop();
	CTTS5*				Sapi();

	CTTSPiper*			m_pPiper;
	CTTS5*				m_pSapi;	// created when first needed
	bool				m_bSapi;
};

#endif // USE_SAPI5
