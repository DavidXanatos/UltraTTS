#include "stdafx.h"
#include "TTSPiper.h"

#include "AudioPlayer.h"
#include "PiperSynth.h"

#include <QJsonDocument>
#include <QJsonObject>

extern "C" {
#include "sonic.h"
}

namespace
{

const int POLL_ACTIVE = 30;		// ms, while speaking
const int POLL_IDLE = 500;		// ms, just enough to close the device eventually

// How far ahead of playback the synthesizer may run, in seconds of speech.
const double MAX_QUEUED_SECONDS = 45.0;

struct SPiece
{
	int Pos;
	int Len;
	bool bParagraph;	// followed by a paragraph break
	bool bSoft;			// cut for length, not at the end of a sentence
};

bool IsCloser(QChar c)
{
	return c == '"' || c == '\'' || c == ')' || c == ']' || c == '}'
		|| c == QChar(0x201C) || c == QChar(0x201D) || c == QChar(0x2019) || c == QChar(0xBB) || c == QChar(0xAB);
}

bool IsTerminator(QChar c)
{
	return c == '.' || c == '!' || c == '?' || c == QChar(0x2026)
		|| c == QChar(0x3002) || c == QChar(0xFF01) || c == QChar(0xFF1F);
}

//
// Whether the '.' at Text[i] ends a sentence. It does not after an initial or
// a one-letter abbreviation ("z.B.", "e.g.", "J. S. Bach"), after a short number
// (German ordinals and dates: "am 3. Mai"), or when the text carries on in lower
// case ("usw. und so"). Getting it wrong is harmless either way - a missed end
// makes a longer piece, a false one a short pause - so this stays simple.
//
bool IsSentenceEnd(const QString& Text, int i, int End)
{
	if (Text[i] != '.')
		return true;

	int Next = i + 1;
	while (Next < End && (Text[Next] == '.' || IsCloser(Text[Next])))
		Next++;
	if (Next >= End)
		return true;
	if (!Text[Next].isSpace())
		return false; // "3.14", "example.com", "z.B."
	while (Next < End && Text[Next].isSpace())
	{
		if (Text[Next] == '\n')
			return true;
		Next++;
	}
	if (Next >= End)
		return true;
	if (Text[Next].isLower())
		return false;

	int Start = i;
	while (Start > 0 && Text[Start - 1].isLetterOrNumber())
		Start--;
	int Length = i - Start;
	if (Length == 0)
		return true;
	if (Length == 1 && Text[Start].isLetter())
		return false;
	bool bNumber = true;
	for (int j = Start; j < i; j++)
		bNumber = bNumber && Text[j].isDigit();
	if (bNumber && Length <= 2)
		return false;
	return true;
}

//
// Cuts text into the pieces that are synthesized and played one at a time.
//
// Sentences, mostly, because that is what the voice models are trained on and
// what keeps the delay before the first sound short. A single line break counts
// as the end of a sentence unless the line looks hard-wrapped - long and not
// ending in punctuation, as text copied out of a PDF does.
//
QList<SPiece> SplitText(const QString& Text, int MaxLength)
{
	QList<SPiece> Pieces;
	const int End = Text.length();

	auto Add = [&](int From, int To, bool bParagraph, bool bSoft) {
		while (From < To && Text[From].isSpace())
			From++;
		while (To > From && Text[To - 1].isSpace())
			To--;
		bool bSpeakable = false;
		for (int j = From; j < To && !bSpeakable; j++)
			bSpeakable = Text[j].isLetterOrNumber();
		if (!bSpeakable)
		{
			// Nothing to say, but a paragraph break still belongs to the
			// piece before it.
			if (bParagraph && !Pieces.isEmpty())
				Pieces.last().bParagraph = true;
			return;
		}
		Pieces.append(SPiece{ From, To - From, bParagraph, bSoft });
	};

	int Start = 0;
	int LineStart = 0;
	for (int i = 0; i < End; i++)
	{
		QChar c = Text[i];

		if (c == '\n')
		{
			int Next = i + 1;
			bool bBlank = false;
			while (Next < End && Text[Next].isSpace())
			{
				bBlank = bBlank || Text[Next] == '\n';
				Next++;
			}

			int Last = i - 1;
			while (Last >= Start && Text[Last].isSpace())
				Last--;
			bool bPunctuated = Last >= Start && (IsTerminator(Text[Last]) || Text[Last] == ':' || Text[Last] == ';' || IsCloser(Text[Last]));
			bool bWrapped = !bBlank && !bPunctuated && (i - LineStart) >= 60;

			LineStart = i + 1;
			if (bWrapped)
				continue;

			Add(Start, i, bBlank, false);
			Start = i + 1;
			continue;
		}

		if (IsTerminator(c) && IsSentenceEnd(Text, i, End))
		{
			int To = i + 1;
			while (To < End && (IsTerminator(Text[To]) || IsCloser(Text[To])))
				To++;
			// "example.com" and "3.14" carry on; only whitespace ends it.
			if (To < End && !Text[To].isSpace() && c.unicode() < 0x3000)
				continue;
			Add(Start, To, false, false);
			Start = To;
			i = To - 1;
			continue;
		}

		if (i - Start >= MaxLength)
		{
			// Too long for one go: cut at the last clause boundary, or failing
			// that at the last space.
			int Cut = -1;
			for (int j = i; j > Start + MaxLength / 2; j--)
			{
				QChar d = Text[j];
				if (d == ',' || d == ';' || d == ':' || d == QChar(0x2013) || d == QChar(0x2014))
				{
					Cut = j + 1;
					break;
				}
			}
			if (Cut == -1)
			{
				for (int j = i; j > Start + MaxLength / 2; j--)
				{
					if (Text[j].isSpace())
					{
						Cut = j;
						break;
					}
				}
			}
			if (Cut == -1)
				Cut = i;
			Add(Start, Cut, false, true);
			Start = Cut;
		}
	}
	Add(Start, End, false, false);

	return Pieces;
}

// Piper's language names where they differ from the ones the language
// detection reports; the two have to agree for automatic voice selection.
QString NormalizeLanguage(const QString& Name)
{
	if (Name == "Farsi")
		return "Persian";
	if (Name == "Kurmanji Kurdish")
		return "Kurdish";
	return Name;
}

}

CTTSPiper::CTTSPiper()
	: m_Gen(0)
{
	m_DefaultRate = 100;
	m_MinRate = 50;
	m_MaxRate = 500;

	m_DefaultPitch = 100;
	m_MinPitch = 50;
	m_MaxPitch = 200;

	m_DefaultVolume = 100;
	m_MinVolume = 0;
	m_MaxVolume = 100;

	m_Rate = m_DefaultRate;
	m_Pitch = m_DefaultPitch;
	m_Volume = m_DefaultVolume;

	m_MaxModelSpeed = 1.5f;
	m_bWordHighlight = false;
	m_SentencePause = 0.2f;
	m_ParagraphPause = 0.45f;
	m_CacheSize = 3;

	m_NextId = 0;
	m_ReportedId = 0;
	m_ReportedWord = -1;
	m_bPendingStop = false;

	m_bQuit = false;
	m_bUnloadAll = false;
	m_NewCacheSize = 0;

	m_pPlayer.reset(new CAudioPlayer());

	m_pTimer = new QTimer(this);
	connect(m_pTimer, SIGNAL(timeout()), this, SLOT(OnPoll()));
	m_pTimer->start(POLL_IDLE);

	m_Thread = std::thread([this]() { EngineThread(); });
}

CTTSPiper::~CTTSPiper()
{
	{
		std::lock_guard<std::mutex> Lock(m_Mutex);
		m_bQuit = true;
		++m_Gen;
		m_Jobs.clear();
	}
	m_Wake.notify_all();
	if (m_Thread.joinable())
		m_Thread.join();

	m_pPlayer.reset();

	ClearVoices();
}

void CTTSPiper::Configure(QSettings* pCfg)
{
	m_MaxModelSpeed = qBound(1.0f, pCfg->value("Piper/MaxModelSpeed", 1.5).toFloat(), 3.0f);
	m_bWordHighlight = pCfg->value("Piper/WordHighlight", false).toBool();
	m_SentencePause = qBound(0, pCfg->value("Piper/SentencePause", 200).toInt(), 5000) / 1000.0f;
	m_ParagraphPause = qBound(0, pCfg->value("Piper/ParagraphPause", 450).toInt(), 5000) / 1000.0f;
	m_CacheSize = qBound(1, pCfg->value("Piper/LoadedVoices", 3).toInt(), 16);

	{
		std::lock_guard<std::mutex> Lock(m_Mutex);
		m_NewCacheSize = m_CacheSize;
	}
	m_Wake.notify_all();
}

//////////////////////////////////////////////////////////////////////////////
// Engine thread

void CTTSPiper::EngineThread()
{
	CPiperSynth Synth(QCoreApplication::applicationDirPath().toStdString());
	Synth.SetSentenceSilence(0);

	for (;;)
	{
		SJob Job;
		{
			std::unique_lock<std::mutex> Lock(m_Mutex);
			m_Wake.wait(Lock, [this]() { return m_bQuit || !m_Jobs.empty() || m_bUnloadAll || m_NewCacheSize; });
			if (m_bQuit)
				break;
			if (m_NewCacheSize)
			{
				Synth.SetCacheSize(m_NewCacheSize);
				m_NewCacheSize = 0;
			}
			if (m_bUnloadAll)
			{
				m_bUnloadAll = false;
				Synth.Clear();
			}
			if (m_Jobs.empty())
				continue;
			Job = std::move(m_Jobs.front());
			m_Jobs.pop_front();
		}

		// Do not run arbitrarily far ahead of playback: a long text would be
		// synthesized in full, and a change of the rate or a stop would throw
		// most of that work away.
		while (!Job.pSink && Job.Gen == m_Gen.load() && m_pPlayer->QueuedSeconds() > MAX_QUEUED_SECONDS)
		{
			std::unique_lock<std::mutex> Lock(m_Mutex);
			if (m_Wake.wait_for(Lock, std::chrono::milliseconds(50), [this]() { return m_bQuit; }))
				break;
		}

		if (!Job.pSink && Job.Gen != m_Gen.load())
			continue; // stopped in the meantime

		std::vector<int16_t> Pcm;
		int SampleRate = 22050;
		std::string Error;
		bool bOk = Synth.Synthesize(Job.Model, Job.Config, Job.Speaker, Job.Text, Job.ModelSpeed, Pcm, SampleRate, Error);
		if (bOk && !Pcm.empty() && Job.Pause > 0)
			Pcm.resize(Pcm.size() + (size_t)(Job.Pause * SampleRate), 0);

		if (Job.pSink)
		{
			std::lock_guard<std::mutex> Lock(Job.pSink->Mutex);
			if (bOk)
			{
				Job.pSink->SampleRate = SampleRate;
				Job.pSink->Pcm.insert(Job.pSink->Pcm.end(), Pcm.begin(), Pcm.end());
			}
			else
				Job.pSink->bFailed = true;
			if (Job.bLast)
			{
				Job.pSink->bDone = true;
				Job.pSink->Done.notify_all();
			}
			continue;
		}

		std::lock_guard<std::mutex> Lock(m_Mutex);
		if (Job.Gen != m_Gen.load())
			continue;
		if (bOk)
		{
			CAudioPlayer::SChunk Chunk;
			Chunk.Id = Job.Id;
			Chunk.SampleRate = SampleRate;
			Chunk.ModelSpeed = Job.ModelSpeed;
			Chunk.Pcm = std::move(Pcm);
			m_pPlayer->Enqueue(std::move(Chunk));
		}
		else if (m_Error.isEmpty())
			m_Error = QString::fromStdString(Error);
		if (Job.bLast)
			m_pPlayer->SetEndOfStream();
	}
}

//////////////////////////////////////////////////////////////////////////////
// Speaking

CTTSPiper::SPiperVoice* CTTSPiper::CurrentVoice()
{
	SPiperVoice* pVoice = m_Voices.value(m_Selected);
	if (!pVoice && !m_VoiceOrder.isEmpty())
		pVoice = m_Voices.value(m_VoiceOrder.first());
	return pVoice;
}

//
// How much of the rate the voice model is asked to deliver itself.
//
// A model speaks faster by shortening its phonemes, which sounds natural up to
// a point and then turns to mush; time-stretching finished audio keeps every
// phoneme intact but adds artefacts of its own. Used together they reach rates
// neither does well alone: the model up to m_MaxModelSpeed, stretching for the
// rest. Slowing down is left to the model entirely.
//
float CTTSPiper::ModelSpeed() const
{
	return qMin(m_Rate / 100.0f, m_MaxModelSpeed);
}

bool CTTSPiper::Speak(const std::wstring& str, bool ProcessXML)
{
	Q_UNUSED(ProcessXML);

	SPiperVoice* pVoice = CurrentVoice();
	if (!pVoice)
	{
		emit Error(tr("No voice is installed. Open the voice manager to download one."));
		return false;
	}

	QString Text = QString::fromStdWString(str);
	QList<SPiece> Pieces = SplitText(Text, 400);
	if (Pieces.isEmpty())
		return false;

	{
		std::lock_guard<std::mutex> Lock(m_Mutex);
		++m_Gen;
		m_Jobs.clear();
		m_pPlayer->Clear();
		m_Error.clear();

		m_Text = Text;
		m_Spans.clear();

		float Speed = ModelSpeed();
		for (int i = 0; i < Pieces.size(); i++)
		{
			const SPiece& Piece = Pieces[i];

			SJob Job;
			Job.Gen = m_Gen.load();
			Job.Id = ++m_NextId;
			Job.Text = Text.mid(Piece.Pos, Piece.Len).simplified().toStdString();
			Job.Model = pVoice->Model;
			Job.Config = pVoice->Config;
			Job.Speaker = pVoice->Speaker;
			Job.ModelSpeed = Speed;
			// The pause is given at natural pace; the player's stretching
			// shortens it along with the speech, the model's part has to be
			// taken off here.
			Job.Pause = (Piece.bSoft ? 0.0f : (Piece.bParagraph ? m_ParagraphPause : m_SentencePause)) / Speed;
			Job.bLast = i == Pieces.size() - 1;
			m_Jobs.push_back(std::move(Job));

			m_Spans.insert(m_NextId, SSpan{ Piece.Pos, Piece.Len });
		}
	}
	m_Wake.notify_all();

	m_bStop = false;
	m_bPause = false;
	m_bPendingStop = false;
	m_ReportedId = 0;
	m_ReportedWord = -1;
	m_pPlayer->SetPaused(false);
	m_pTimer->start(POLL_ACTIVE);

	return true;
}

void CTTSPiper::Abort()
{
	std::lock_guard<std::mutex> Lock(m_Mutex);
	++m_Gen;
	m_Jobs.clear();
	m_pPlayer->Clear();
}

void CTTSPiper::Stop()
{
	bool bWasSpeaking = !m_bStop;

	Abort();

	m_bStop = true;
	m_bPause = false;
	m_pPlayer->SetPaused(false);
	m_pTimer->start(POLL_IDLE);

	// The application expects to be told that speech has ended, and to be told
	// after Stop has returned - which is how SAPI behaves, with its end of
	// stream event arriving through the message queue.
	if (bWasSpeaking && !m_bPendingStop)
	{
		m_bPendingStop = true;
		QTimer::singleShot(0, this, SLOT(OnDeferredStop()));
	}
}

void CTTSPiper::OnDeferredStop()
{
	// Not if something new was started in the meantime.
	if (!m_bPendingStop)
		return;
	m_bPendingStop = false;
	OnStop();
}

void CTTSPiper::Pause()
{
	if (m_bStop)
		return;
	m_bPause = !m_bPause;
	m_pPlayer->SetPaused(m_bPause);
}

void CTTSPiper::Skip(int SkipNum)
{
	Q_UNUSED(SkipNum);
}

void CTTSPiper::OnPoll()
{
	if (!m_pPlayer->Poll())
	{
		// No audio device. Report it once and give up on this text; trying
		// again on every poll would only repeat the failure.
		if (!m_bStop)
		{
			emit Error(QString::fromStdString(m_pPlayer->LastError()));
			Abort();
			m_bStop = true;
			m_bPause = false;
			m_pTimer->start(POLL_IDLE);
			OnStop();
		}
		return;
	}

	if (m_bStop)
		return;

	QString Message;
	{
		std::lock_guard<std::mutex> Lock(m_Mutex);
		Message.swap(m_Error);
	}
	if (!Message.isEmpty())
		emit Error(Message);

	quint64 Id = 0;
	double Fraction = 0;
	uint64_t PlayerId = 0;
	if (m_pPlayer->GetPosition(PlayerId, Fraction))
	{
		Id = PlayerId;
		ReportProgress(Id, Fraction);
	}

	if (m_pPlayer->IsDrained())
	{
		m_bStop = true;
		m_bPause = false;
		m_pTimer->start(POLL_IDLE);
		OnStop();
	}
}

void CTTSPiper::ReportProgress(quint64 Id, double Fraction)
{
	auto I = m_Spans.constFind(Id);
	if (I == m_Spans.constEnd())
		return;
	const SSpan& Span = I.value();

	if (!m_bWordHighlight)
	{
		if (Id != m_ReportedId)
		{
			m_ReportedId = Id;
			OnProgress(Span.Pos, Span.Len, m_Text.length());
		}
		return;
	}

	//
	// Piper does not say when which word is spoken, so the word is estimated
	// from how far into the sentence playback is, taking each word's share of
	// the time to be its share of the characters. Digits count for more: "2026"
	// is four characters and a mouthful.
	//
	QString Sentence = m_Text.mid(Span.Pos, Span.Len);
	struct SWord { int Pos; int Len; double Weight; };
	QList<SWord> Words;
	double Total = 0;
	for (int i = 0; i < Sentence.length(); )
	{
		while (i < Sentence.length() && Sentence[i].isSpace())
			i++;
		int From = i;
		double Weight = 0;
		for (; i < Sentence.length() && !Sentence[i].isSpace(); i++)
		{
			QChar c = Sentence[i];
			Weight += c.isDigit() ? 4.0 : (c.isLetter() ? 1.0 : (c == ',' || c == ';' || c == ':' ? 3.0 : 0.3));
		}
		if (i > From)
		{
			Words.append(SWord{ From, i - From, Weight + 0.5 });
			Total += Weight + 0.5;
		}
	}
	if (Words.isEmpty() || Total <= 0)
		return;

	int Index = Words.size() - 1;
	double Sum = 0;
	for (int i = 0; i < Words.size(); i++)
	{
		Sum += Words[i].Weight;
		if (Fraction * Total < Sum)
		{
			Index = i;
			break;
		}
	}

	if (Id != m_ReportedId || Index != m_ReportedWord)
	{
		m_ReportedId = Id;
		m_ReportedWord = Index;
		OnProgress(Span.Pos + Words[Index].Pos, Words[Index].Len, m_Text.length());
	}
}

bool CTTSPiper::Speak2Wave(const std::wstring& path, const std::wstring& str, bool ProcessXML)
{
	Q_UNUSED(ProcessXML);

	SPiperVoice* pVoice = CurrentVoice();
	if (!pVoice)
		return false;

	QString Text = QString::fromStdWString(str);
	QList<SPiece> Pieces = SplitText(Text, 400);
	if (Pieces.isEmpty())
		return false;

	auto pSink = std::make_shared<SWaveSink>();
	float Speed = ModelSpeed();
	{
		std::lock_guard<std::mutex> Lock(m_Mutex);
		for (int i = 0; i < Pieces.size(); i++)
		{
			SJob Job;
			Job.Text = Text.mid(Pieces[i].Pos, Pieces[i].Len).simplified().toStdString();
			Job.Model = pVoice->Model;
			Job.Config = pVoice->Config;
			Job.Speaker = pVoice->Speaker;
			Job.ModelSpeed = Speed;
			Job.Pause = (Pieces[i].bSoft ? 0.0f : (Pieces[i].bParagraph ? m_ParagraphPause : m_SentencePause)) / Speed;
			Job.bLast = i == Pieces.size() - 1;
			Job.pSink = pSink;
			m_Jobs.push_back(std::move(Job));
		}
	}
	m_Wake.notify_all();

	std::vector<int16_t> Pcm;
	int SampleRate;
	{
		std::unique_lock<std::mutex> Lock(pSink->Mutex);
		pSink->Done.wait(Lock, [&]() { return pSink->bDone; });
		if (pSink->bFailed || pSink->Pcm.empty())
			return false;
		Pcm.swap(pSink->Pcm);
		SampleRate = pSink->SampleRate;
	}

	// The same stretching the player does, in one go.
	float Stretch = (m_Rate / 100.0f) / Speed;
	float Pitch = m_Pitch / 100.0f;
	int Count = (int)Pcm.size();
	if (qAbs(Stretch - 1.0f) > 0.01f || qAbs(Pitch - 1.0f) > 0.01f)
	{
		Pcm.resize((size_t)(Pcm.size() / qMin(Stretch, 1.0f)) + 8192);
		Count = sonicChangeShortSpeed(Pcm.data(), Count, Stretch, Pitch, 1.0f, m_Volume / 100.0f, 0, SampleRate, 1);
	}

	QFile File(QString::fromStdWString(path));
	if (!File.open(QIODevice::WriteOnly))
		return false;

	quint32 DataSize = (quint32)Count * 2;
	QDataStream Out(&File);
	Out.setByteOrder(QDataStream::LittleEndian);
	Out.writeRawData("RIFF", 4);
	Out << (quint32)(DataSize + 36);
	Out.writeRawData("WAVEfmt ", 8);
	Out << (quint32)16 << (quint16)1 << (quint16)1 << (quint32)SampleRate << (quint32)(SampleRate * 2) << (quint16)2 << (quint16)16;
	Out.writeRawData("data", 4);
	Out << DataSize;
	Out.writeRawData((const char*)Pcm.data(), DataSize);

	return File.error() == QFile::NoError;
}

//////////////////////////////////////////////////////////////////////////////
// Settings

void CTTSPiper::SetRate(int Rate)
{
	m_Rate = qBound(m_MinRate, Rate, m_MaxRate);
	m_pPlayer->SetSpeed(m_Rate / 100.0f);
}

void CTTSPiper::SetPitch(int Pitch)
{
	m_Pitch = qBound(m_MinPitch, Pitch, m_MaxPitch);
	m_pPlayer->SetPitch(m_Pitch / 100.0f);
}

void CTTSPiper::SetVolume(int Volume)
{
	m_Volume = qBound(m_MinVolume, Volume, m_MaxVolume);
	m_pPlayer->SetVolume(m_Volume / 100.0f);
}

//////////////////////////////////////////////////////////////////////////////
// Voices

std::vector<SVoice*> CTTSPiper::GetVoices()
{
	std::vector<SVoice*> Voices;
	foreach(const QString& Name, m_VoiceOrder)
		Voices.push_back(m_Voices.value(Name));
	return Voices;
}

bool CTTSPiper::SelectVoice(const std::wstring& name)
{
	QString Name = QString::fromStdWString(name);
	if (!m_Voices.contains(Name))
		return false;
	m_Selected = Name;
	return true;
}

void CTTSPiper::ClearVoices()
{
	qDeleteAll(m_Voices);
	m_Voices.clear();
	m_VoiceOrder.clear();

	// The files may be about to change or go; do not keep them loaded.
	{
		std::lock_guard<std::mutex> Lock(m_Mutex);
		m_bUnloadAll = true;
	}
	m_Wake.notify_all();
}

bool CTTSPiper::EnumVoices(const std::wstring& regKey)
{
	QDir Dir(QString::fromStdWString(regKey));
	if (!Dir.exists())
		return false;

	foreach(const QString& FileName, Dir.entryList(QStringList() << "*.onnx", QDir::Files, QDir::Name))
	{
		QString ModelPath = Dir.filePath(FileName);
		QString ConfigPath = ModelPath + ".json";

		QFile ConfigFile(ConfigPath);
		if (!ConfigFile.open(QIODevice::ReadOnly))
			continue; // half a download, or not a Piper voice
		QJsonObject Config = QJsonDocument::fromJson(ConfigFile.readAll()).object();
		if (!Config.contains("phoneme_id_map") && !Config.contains("audio"))
			continue;

		QString Name = FileName.left(FileName.length() - 5);

		QJsonObject Language = Config.value("language").toObject();
		QString Code = Language.value("code").toString();
		if (Code.isEmpty())
			Code = Name.section('-', 0, 0); // de_DE-thorsten-medium
		QString LangName = Language.value("name_english").toString();
		if (LangName.isEmpty())
		{
			QLocale Locale(Code);
			LangName = Locale.language() == QLocale::C ? Code : QLocale::languageToString(Locale.language());
		}
		LangName = NormalizeLanguage(LangName);

		auto AddVoice = [&](const QString& VoiceName, int Speaker) {
			if (m_Voices.contains(VoiceName))
				return;
			SPiperVoice* pVoice = new SPiperVoice();
			pVoice->Name = VoiceName.toStdWString();
			pVoice->Vendor = L"Piper";
			pVoice->Age = SVoice::eAdult;
			pVoice->Gender = SVoice::eNeutral;
			pVoice->LangID = 0;
			pVoice->Lang = LangName.toStdWString();
			pVoice->Sapi4 = false;
			pVoice->Model = ModelPath.toStdString();
			pVoice->Config = ConfigPath.toStdString();
			pVoice->Speaker = Speaker;
			m_Voices.insert(VoiceName, pVoice);
			m_VoiceOrder.append(VoiceName);
		};

		AddVoice(Name, 0);

		//
		// A model with several speakers is really several voices. They are
		// offered individually as long as there are few enough to choose from;
		// the research corpora with hundreds of speakers stay one voice.
		//
		QJsonObject Speakers = Config.value("speaker_id_map").toObject();
		if (Speakers.size() > 1 && Speakers.size() <= 20)
		{
			QMap<int, QString> ById;
			for (auto I = Speakers.constBegin(); I != Speakers.constEnd(); ++I)
				ById.insert(I.value().toInt(), I.key());
			for (auto I = ById.constBegin(); I != ById.constEnd(); ++I)
			{
				if (I.key() != 0)
					AddVoice(Name + " #" + I.value(), I.key());
			}
		}
	}

	return true;
}
