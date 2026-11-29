#include "PiperSynth.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <stdexcept>

#ifdef _WIN32
// Both libraries are linked statically. Their headers know only "building the
// DLL" and "using the DLL" on Windows; the former is the one that declares
// plain functions.
#ifndef LIBESPEAK_NG_EXPORT
#define LIBESPEAK_NG_EXPORT 1
#endif
#ifndef BUILDING_LIBPIPER
#define BUILDING_LIBPIPER
#endif
#endif

#include <espeak-ng/speak_lib.h>

#include "piper.h"

struct CPiperSynth::SImpl
{
	struct SLoaded
	{
		std::string ModelPath;
		piper_synthesizer* pSynth = nullptr;
	};

	std::string DataDir;
	std::string EspeakDataPath;

	// Most recently used first.
	std::list<SLoaded> Voices;
	size_t CacheSize = 3;
	float SentenceSilence = 0.2f;

	void Free(SLoaded& Loaded)
	{
		if (!Loaded.pSynth)
			return;
		piper_free(Loaded.pSynth);
		Loaded.pSynth = nullptr;
	}

	//
	// libpiper shuts espeak-ng down whenever a voice is freed, although
	// espeak-ng is shared by all of them. With other voices still loaded it has
	// to be brought back up, or the next sentence from one of those would run
	// into a terminated espeak-ng.
	//
	void Drop(std::list<SLoaded>::iterator I)
	{
		Free(*I);
		Voices.erase(I);
		if (!Voices.empty())
			espeak_Initialize(AUDIO_OUTPUT_SYNCHRONOUS, 0, EspeakDataPath.c_str(), 0);
	}

	piper_synthesizer* Get(const std::string& modelPath, const std::string& configPath)
	{
		for (auto I = Voices.begin(); I != Voices.end(); ++I)
		{
			if (I->ModelPath == modelPath)
			{
				Voices.splice(Voices.begin(), Voices, I);
				return Voices.front().pSynth;
			}
		}

		// Make room first: two medium models loaded at once are a few hundred
		// megabytes, and the one about to go is not needed for loading the next.
		while (!Voices.empty() && Voices.size() >= std::max<size_t>(CacheSize, 1))
			Drop(std::prev(Voices.end()));

		piper_create_options Options;
		piper_init_create_options(&Options);
		Options.model_path = modelPath.c_str();
		Options.config_path = configPath.empty() ? nullptr : configPath.c_str();
		Options.espeak_data_path = EspeakDataPath.c_str();
		Options.data_dir = DataDir.c_str();

		piper_synthesizer* pSynth = piper_create_with_options(&Options);
		if (!pSynth)
			throw std::runtime_error("the voice could not be loaded - its files may be damaged, or it needs a dictionary that is not installed");

		SLoaded Loaded;
		Loaded.ModelPath = modelPath;
		Loaded.pSynth = pSynth;
		Voices.push_front(Loaded);
		return pSynth;
	}
};

CPiperSynth::CPiperSynth(const std::string& dataDir)
	: m(new SImpl)
{
	m->DataDir = dataDir;
	m->EspeakDataPath = dataDir + "/espeak-ng-data";
}

CPiperSynth::~CPiperSynth()
{
	for (auto& Loaded : m->Voices)
		m->Free(Loaded);
}

void CPiperSynth::SetCacheSize(size_t count)
{
	m->CacheSize = std::max<size_t>(count, 1);
	while (m->Voices.size() > m->CacheSize)
		m->Drop(std::prev(m->Voices.end()));
}

void CPiperSynth::SetSentenceSilence(float seconds)
{
	m->SentenceSilence = std::max(seconds, 0.0f);
}

bool CPiperSynth::Load(const std::string& modelPath, const std::string& configPath, std::string& error)
{
	try
	{
		m->Get(modelPath, configPath);
		return true;
	}
	catch (const std::exception& e)
	{
		error = e.what();
	}
	catch (...)
	{
		error = "unknown error";
	}
	return false;
}

void CPiperSynth::Clear()
{
	for (auto& Loaded : m->Voices)
		m->Free(Loaded);
	m->Voices.clear();
}

bool CPiperSynth::Synthesize(const std::string& modelPath, const std::string& configPath, int speaker,
	const std::string& textUtf8, float speed,
	std::vector<int16_t>& pcm, int& sampleRate, std::string& error)
{
	pcm.clear();

	try
	{
		piper_synthesizer* pSynth = m->Get(modelPath, configPath);

		if (speed < 0.1f)
			speed = 0.1f;

		piper_synthesize_options Options = piper_default_synthesize_options(pSynth);
		Options.length_scale /= speed;
		Options.speaker_id = speaker > 0 ? speaker : 0;

		if (piper_synthesize_start(pSynth, textUtf8.c_str(), &Options) != PIPER_OK)
			throw std::runtime_error("the text could not be prepared for this voice");

		// One chunk per sentence espeak-ng finds in the text.
		for (;;)
		{
			piper_audio_chunk Chunk;
			int Result = piper_synthesize_next(pSynth, &Chunk);
			if (Result != PIPER_OK && Result != PIPER_DONE)
				throw std::runtime_error("synthesis failed");

			if (Chunk.samples && Chunk.num_samples)
			{
				sampleRate = Chunk.sample_rate;
				size_t Offset = pcm.size();
				pcm.resize(Offset + Chunk.num_samples);
				for (size_t i = 0; i < Chunk.num_samples; i++)
				{
					float Sample = Chunk.samples[i] * 32767.0f;
					pcm[Offset + i] = (int16_t)std::lrintf(std::min(std::max(Sample, -32767.0f), 32767.0f));
				}
			}

			if (Result == PIPER_DONE)
				break;
		}

		if (!pcm.empty() && m->SentenceSilence > 0)
			pcm.resize(pcm.size() + (size_t)(m->SentenceSilence * sampleRate), 0);

		return true;
	}
	catch (const std::exception& e)
	{
		error = e.what();
	}
	catch (...)
	{
		error = "unknown error";
	}
	return false;
}
