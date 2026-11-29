#pragma once

#include "../Sapi/TTS.h"

#include <QObject>
#include <QHash>
#include <QString>
#include <QTimer>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

class CAudioPlayer;
class QSettings;

//
// The Linux speech backend: Piper, a neural TTS running offline through
// onnxruntime.
//
// Unlike SAPI, Piper is a plain function from text to audio - it neither plays
// anything nor knows how far playback has got. So this class cuts the text into
// sentences, has a worker thread synthesize them ahead of time, and plays the
// results in order; the sentence being played is what gets reported as
// progress. Speech starts as soon as the first sentence is ready, no matter how
// long the text is.
//
// Voices are pairs of files, <name>.onnx and <name>.onnx.json, in a directory.
//
class CTTSPiper : public QObject, public CTTS_Impl
{
	Q_OBJECT

public:
	CTTSPiper();
	virtual ~CTTSPiper();

	bool		Speak(const std::wstring& str, bool ProcessXML = false) override;
	bool		Speak2Wave(const std::wstring& path, const std::wstring& str, bool ProcessXML = false) override;
	void		Pause() override;
	void		Skip(int SkipNum) override;
	void		Inject(const std::wstring& str) override { Q_UNUSED(str); }
	void		Stop() override;

	// Rate and pitch are percentages of the voice's natural ones, so 100 is
	// unchanged and 300 is three times as fast. Volume is 0 to 100.
	void		SetRate(int Rate) override;
	int			GetRate() override { return m_Rate; }
	void		SetPitch(int Pitch) override;
	int			GetPitch() override { return m_Pitch; }
	void		SetVolume(int Volume) override;
	int			GetVolume() override { return m_Volume; }

	std::vector<SVoice*> GetVoices() override;
	bool		SelectVoice(const std::wstring& name) override;

	// regKey is the directory holding the voices.
	bool		EnumVoices(const std::wstring& regKey = L"") override;
	void		ClearVoices() override;

	// Reads the Piper/* settings; call again after they change.
	void		Configure(QSettings* pCfg);

	QString		GetSelectedVoice() const { return m_Selected; }

signals:
	// Something went wrong that the user should know about - a voice that
	// does not load, no audio device.
	void		Error(const QString& Message);

private slots:
	void		OnPoll();
	void		OnDeferredStop();

private:
	struct SPiperVoice : SVoice
	{
		std::string Model;
		std::string Config;
		int Speaker = 0;
	};

	struct SWaveSink
	{
		std::mutex Mutex;
		std::condition_variable Done;
		bool bDone = false;
		bool bFailed = false;
		int SampleRate = 22050;
		std::vector<int16_t> Pcm;
	};

	struct SJob
	{
		quint64 Gen = 0;
		quint64 Id = 0;
		std::string Text;
		std::string Model;
		std::string Config;
		int Speaker = 0;
		float ModelSpeed = 1.0f;
		float Pause = 0.0f;		// seconds of silence after it, at natural speed
		bool bLast = false;
		std::shared_ptr<SWaveSink> pSink;
	};

	struct SSpan
	{
		int Pos = 0;
		int Len = 0;
	};

	void		EngineThread();
	SPiperVoice* CurrentVoice();
	float		ModelSpeed() const;
	void		Abort();
	void		ReportProgress(quint64 Id, double Fraction);

	QHash<QString, SPiperVoice*> m_Voices;
	QStringList	m_VoiceOrder;
	QString		m_Selected;

	int			m_Rate;
	int			m_Pitch;
	int			m_Volume;

	float		m_MaxModelSpeed;
	bool		m_bWordHighlight;
	float		m_SentencePause;
	float		m_ParagraphPause;
	int			m_CacheSize;

	// The text being spoken, and where each queued piece of it is.
	QString		m_Text;
	QHash<quint64, SSpan> m_Spans;
	quint64		m_NextId;
	quint64		m_ReportedId;
	int			m_ReportedWord;
	bool		m_bPendingStop;

	QTimer*		m_pTimer;

	std::unique_ptr<CAudioPlayer> m_pPlayer;

	// Shared with the engine thread, under m_Mutex.
	std::mutex	m_Mutex;
	std::condition_variable m_Wake;
	std::deque<SJob> m_Jobs;
	std::atomic<quint64> m_Gen;
	bool		m_bQuit;
	bool		m_bUnloadAll;
	int			m_NewCacheSize;
	QString		m_Error;

	std::thread	m_Thread;
};
