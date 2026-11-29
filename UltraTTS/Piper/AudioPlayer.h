#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

//
// Plays queued pieces of 16-bit mono PCM through the default audio device,
// time-stretching them on the way out.
//
// The stretching (sonic) sits in the playback path rather than being applied
// when the audio is synthesized, so that moving the rate slider is heard at
// once instead of after everything already synthesized has been played.
//
// Thread model: Enqueue and SetEndOfStream may be called from any thread (the
// synthesis thread does). Everything else, Poll in particular, belongs to one
// thread - the one that owns the device.
//
class CAudioPlayer
{
public:
	struct SChunk
	{
		uint64_t Id = 0;
		int SampleRate = 22050;
		// How much of the requested speed the synthesizer already applied; the
		// player makes up the difference.
		float ModelSpeed = 1.0f;
		std::vector<int16_t> Pcm;
	};

	CAudioPlayer();
	~CAudioPlayer();

	void Enqueue(SChunk&& chunk);
	// Nothing more is coming: play out what is queued, then report IsDrained.
	void SetEndOfStream();

	// Drops everything queued and whatever is half played.
	void Clear();

	void SetPaused(bool bPaused);

	// Total speed relative to the voice's natural pace, pitch as a factor, and
	// volume from 0 to 1.
	void SetSpeed(float speed);
	void SetPitch(float pitch);
	void SetVolume(float volume);

	//
	// Device housekeeping: opens the device when there is something to play,
	// reopens it when the sample rate changes, and closes it once idle. Has to
	// be called regularly while audio is queued.
	//
	// Returns false if the device could not be opened; LastError says why.
	//
	bool Poll();

	// Which chunk is being played and how far into it, as a fraction.
	bool GetPosition(uint64_t& id, double& fraction);

	// True once end of stream was signalled and everything has been played.
	bool IsDrained();

	// Seconds of not yet played audio in the queue, at natural speed.
	double QueuedSeconds();

	std::string LastError();

private:
	struct SImpl;
	std::unique_ptr<SImpl> m;
};
