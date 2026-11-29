#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

//
// Thin wrapper around the Piper engine: text in, 16-bit mono PCM out.
//
// Deliberately free of Qt and of Piper's own headers, to keep the engine a
// plain C++ island the rest of the application talks to through this class.
//
// Not thread safe, and more than that: espeak-ng, which Piper uses to turn text
// into phonemes, is a process-wide singleton. There must be one CPiperSynth,
// and all calls must come from the same thread.
//
class CPiperSynth
{
public:
	// dataDir holds espeak-ng-data/ and, for the voices that need them, the
	// Chinese (g2pw/) and Japanese (openjtalk/) dictionaries.
	explicit CPiperSynth(const std::string& dataDir);
	~CPiperSynth();

	// How many voice models are kept loaded. Switching between the voices of a
	// mixed-language text is instant as long as they all fit.
	void SetCacheSize(size_t count);

	// Silence appended after each synthesized piece of text, in seconds of
	// output audio.
	void SetSentenceSilence(float seconds);

	// Loads the voice if it is not loaded already. Synthesize does this on its
	// own; calling it up front just moves the delay.
	bool Load(const std::string& modelPath, const std::string& configPath, std::string& error);

	//
	// speed is applied by the model itself (its length scale): 1.0 is the
	// voice's natural pace, 2.0 twice as fast. Quality suffers beyond about
	// 1.5; larger factors are better left to time-stretching the result.
	//
	// speaker selects a speaker of a multi-speaker model and is ignored
	// otherwise.
	//
	bool Synthesize(const std::string& modelPath, const std::string& configPath, int speaker,
		const std::string& textUtf8, float speed,
		std::vector<int16_t>& pcm, int& sampleRate, std::string& error);

	// Unloads all voices, so that their files can be replaced or deleted.
	void Clear();

private:
	struct SImpl;
	std::unique_ptr<SImpl> m;
};
