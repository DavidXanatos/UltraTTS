#include "AudioPlayer.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>
#include <mutex>

#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"

extern "C" {
#include "sonic.h"
}

struct CAudioPlayer::SImpl
{
	std::mutex Mutex;

	std::deque<SChunk> Queue;	// front() is the one being played
	size_t Offset = 0;			// samples of front() already handed to sonic
	size_t QueuedSamples = 0;	// not yet handed to sonic, over the whole queue
	bool bEndOfStream = false;
	bool bFlushed = false;
	bool bDrained = false;
	bool bPaused = false;

	float Speed = 1.0f;
	float Pitch = 1.0f;
	float Volume = 1.0f;

	sonicStream Stream = nullptr;
	int StreamRate = 0;

	// The device is touched by the owning thread only, and never with Mutex
	// held: stopping it waits for the callback, which takes Mutex.
	ma_device Device;
	bool bDevice = false;
	bool bStarted = false;
	int DeviceRate = 0;
	bool bIdle = false;
	std::chrono::steady_clock::time_point IdleSince;

	std::string Error;

	static void DataCallback(ma_device* pDevice, void* pOutput, const void*, ma_uint32 frameCount)
	{
		((SImpl*)pDevice->pUserData)->Fill((int16_t*)pOutput, (int)frameCount);
	}

	void ApplySettings()
	{
		if (!Stream)
			return;
		float ModelSpeed = Queue.empty() ? 1.0f : Queue.front().ModelSpeed;
		if (ModelSpeed < 0.05f)
			ModelSpeed = 0.05f;
		sonicSetSpeed(Stream, std::min(std::max(Speed / ModelSpeed, 0.1f), 8.0f));
		sonicSetPitch(Stream, Pitch);
		sonicSetVolume(Stream, Volume);
	}

	void Fill(int16_t* pOut, int Need)
	{
		std::lock_guard<std::mutex> Lock(Mutex);

		while (Need > 0 && Stream && !bPaused)
		{
			int Got = sonicReadShortFromStream(Stream, pOut, Need);
			pOut += Got;
			Need -= Got;
			if (Need == 0)
				break;

			// sonic has run dry, give it more input.
			if (!Queue.empty() && Offset >= Queue.front().Pcm.size())
			{
				Queue.pop_front();
				Offset = 0;
				ApplySettings();
			}
			if (Queue.empty())
			{
				if (bEndOfStream && !bFlushed)
				{
					sonicFlushStream(Stream);
					bFlushed = true;
					continue;
				}
				if (bEndOfStream && sonicSamplesAvailable(Stream) == 0)
					bDrained = true;
				break; // nothing to play, or waiting for the synthesizer
			}

			SChunk& Chunk = Queue.front();
			if (Chunk.SampleRate != StreamRate)
				break; // Poll will reopen the device at the new rate

			if (Offset == 0)
				ApplySettings();

			int Count = (int)std::min<size_t>(Chunk.Pcm.size() - Offset, 2048);
			sonicWriteShortToStream(Stream, Chunk.Pcm.data() + Offset, Count);
			Offset += Count;
			QueuedSamples -= std::min<size_t>(QueuedSamples, Count);
		}

		if (Need > 0)
			memset(pOut, 0, Need * sizeof(int16_t));
	}

	void CloseDevice()
	{
		if (bDevice)
		{
			ma_device_uninit(&Device);
			bDevice = false;
			bStarted = false;
		}
	}

	bool OpenDevice(int SampleRate)
	{
		CloseDevice();

		ma_device_config Config = ma_device_config_init(ma_device_type_playback);
		Config.playback.format = ma_format_s16;
		Config.playback.channels = 1;
		Config.sampleRate = SampleRate;
		Config.dataCallback = DataCallback;
		Config.pUserData = this;
		Config.periodSizeInMilliseconds = 20;
		Config.pulse.pStreamNamePlayback = "UltraTTS";

		ma_result Result = ma_device_init(nullptr, &Config, &Device);
		if (Result != MA_SUCCESS)
		{
			std::lock_guard<std::mutex> Lock(Mutex);
			Error = std::string("cannot open the audio device: ") + ma_result_description(Result);
			return false;
		}
		bDevice = true;
		DeviceRate = SampleRate;

		{
			std::lock_guard<std::mutex> Lock(Mutex);
			if (Stream)
				sonicDestroyStream(Stream);
			Stream = sonicCreateStream(SampleRate, 1);
			StreamRate = SampleRate;
			bFlushed = false;
			ApplySettings();
		}

		Result = ma_device_start(&Device);
		if (Result != MA_SUCCESS)
		{
			CloseDevice();
			std::lock_guard<std::mutex> Lock(Mutex);
			Error = std::string("cannot start the audio device: ") + ma_result_description(Result);
			return false;
		}
		bStarted = true;
		return true;
	}
};

CAudioPlayer::CAudioPlayer() : m(new SImpl) {}

CAudioPlayer::~CAudioPlayer()
{
	m->CloseDevice();
	if (m->Stream)
		sonicDestroyStream(m->Stream);
}

void CAudioPlayer::Enqueue(SChunk&& chunk)
{
	if (chunk.Pcm.empty())
		return;
	std::lock_guard<std::mutex> Lock(m->Mutex);
	m->QueuedSamples += chunk.Pcm.size();
	m->Queue.push_back(std::move(chunk));
	m->bEndOfStream = false;
	m->bFlushed = false;
	m->bDrained = false;
}

void CAudioPlayer::SetEndOfStream()
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	m->bEndOfStream = true;
	// With no device running there is no callback to notice the end.
	if (m->Queue.empty() && (!m->Stream || sonicSamplesAvailable(m->Stream) == 0))
		m->bDrained = true;
}

void CAudioPlayer::Clear()
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	m->Queue.clear();
	m->Offset = 0;
	m->QueuedSamples = 0;
	m->bEndOfStream = false;
	m->bFlushed = false;
	m->bDrained = false;
	if (m->Stream)
	{
		// sonic has no reset; a new stream is the way to drop what it holds.
		sonicDestroyStream(m->Stream);
		m->Stream = sonicCreateStream(m->StreamRate, 1);
		m->ApplySettings();
	}
}

void CAudioPlayer::SetPaused(bool bPaused)
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	m->bPaused = bPaused;
}

void CAudioPlayer::SetSpeed(float speed)
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	m->Speed = speed;
	m->ApplySettings();
}

void CAudioPlayer::SetPitch(float pitch)
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	m->Pitch = pitch;
	m->ApplySettings();
}

void CAudioPlayer::SetVolume(float volume)
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	m->Volume = volume;
	m->ApplySettings();
}

bool CAudioPlayer::Poll()
{
	int WantRate = 0;
	bool bIdle = false;
	{
		std::lock_guard<std::mutex> Lock(m->Mutex);
		if (!m->Queue.empty())
		{
			// The chunk at the front may still be draining through sonic at the
			// old rate; only switch once it is the next one's turn.
			const SChunk& Front = m->Queue.front();
			if (!m->Stream || !m->bDevice)
				WantRate = Front.SampleRate;
			else if (Front.SampleRate != m->StreamRate && sonicSamplesAvailable(m->Stream) == 0)
				WantRate = Front.SampleRate;
		}
		else
			bIdle = !m->Stream || sonicSamplesAvailable(m->Stream) == 0;
	}

	if (WantRate)
	{
		m->bIdle = false;
		if (!m->bDevice || m->DeviceRate != WantRate)
			return m->OpenDevice(WantRate);
	}
	else if (bIdle && m->bDevice)
	{
		// Let go of the device after a while of having nothing to play, so an
		// idle UltraTTS does not hold an audio stream open - but not at once,
		// or every pause between two texts would reopen it.
		auto Now = std::chrono::steady_clock::now();
		if (!m->bIdle)
		{
			m->bIdle = true;
			m->IdleSince = Now;
		}
		else if (Now - m->IdleSince > std::chrono::seconds(5))
			m->CloseDevice();
	}
	else
		m->bIdle = false;

	return true;
}

bool CAudioPlayer::GetPosition(uint64_t& id, double& fraction)
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	if (m->Queue.empty())
		return false;
	const SChunk& Front = m->Queue.front();
	id = Front.Id;
	fraction = Front.Pcm.empty() ? 0.0 : (double)m->Offset / (double)Front.Pcm.size();
	return true;
}

bool CAudioPlayer::IsDrained()
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	return m->bDrained;
}

double CAudioPlayer::QueuedSeconds()
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	int Rate = m->Queue.empty() ? 22050 : m->Queue.front().SampleRate;
	return (double)m->QueuedSamples / (double)Rate;
}

std::string CAudioPlayer::LastError()
{
	std::lock_guard<std::mutex> Lock(m->Mutex);
	return m->Error;
}
