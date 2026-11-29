//
// Headless check of the speech path, without the GUI:
//
//   synthtest <data-dir> <voice.onnx> <out.wav|-> <rate%> [play] < text
//
// Synthesizes standard input line by line the way the application does - part
// of the speed-up in the model, the rest by time-stretching - and writes the
// result to a WAV file, plays it through the audio device, or both.
//
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

#include "../UltraTTS/Piper/AudioPlayer.h"
#include "../UltraTTS/Piper/PiperSynth.h"

extern "C" {
#include "sonic.h"
}

static void WriteWav(const std::string& path, const std::vector<int16_t>& pcm, int rate)
{
	std::ofstream f(path, std::ios::binary);
	uint32_t dataSize = (uint32_t)(pcm.size() * 2), riffSize = dataSize + 36, fmtSize = 16, byteRate = rate * 2, r = rate;
	uint16_t pcmFormat = 1, channels = 1, blockAlign = 2, bits = 16;
	f.write("RIFF", 4); f.write((char*)&riffSize, 4); f.write("WAVEfmt ", 8); f.write((char*)&fmtSize, 4);
	f.write((char*)&pcmFormat, 2); f.write((char*)&channels, 2); f.write((char*)&r, 4); f.write((char*)&byteRate, 4);
	f.write((char*)&blockAlign, 2); f.write((char*)&bits, 2); f.write("data", 4); f.write((char*)&dataSize, 4);
	f.write((char*)pcm.data(), dataSize);
}

int main(int argc, char* argv[])
{
	if (argc < 5)
	{
		fprintf(stderr, "usage: %s <data-dir> <voice.onnx> <out.wav|-> <rate%%> [play]\n", argv[0]);
		return 2;
	}
	std::string Model = argv[2], Out = argv[3];
	float Speed = (float)atof(argv[4]) / 100.0f;
	bool bPlay = argc > 5 && !strcmp(argv[5], "play");
	float ModelSpeed = Speed > 1.5f ? 1.5f : Speed;

	CPiperSynth Synth(argv[1]);
	CAudioPlayer Player;
	Player.SetSpeed(Speed);

	std::vector<int16_t> All;
	int Rate = 22050;
	double SynthSeconds = 0, AudioSeconds = 0;
	uint64_t Id = 0;

	std::string Line, Error;
	while (std::getline(std::cin, Line))
	{
		if (Line.empty())
			continue;
		std::vector<int16_t> Pcm;
		auto Start = std::chrono::steady_clock::now();
		if (!Synth.Synthesize(Model, Model + ".json", 0, Line, ModelSpeed, Pcm, Rate, Error))
		{
			fprintf(stderr, "synthesis failed: %s\n", Error.c_str());
			return 1;
		}
		double Took = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
		SynthSeconds += Took;
		AudioSeconds += (double)Pcm.size() / Rate;
		fprintf(stderr, "%6.2fs audio in %5.2fs  %s\n", (double)Pcm.size() / Rate, Took, Line.substr(0, 50).c_str());

		// The same stretch the player applies, done offline for the file.
		int Count = (int)Pcm.size();
		std::vector<int16_t> Stretched(Pcm);
		Stretched.resize(Pcm.size() * 2 + 4096);
		Count = sonicChangeShortSpeed(Stretched.data(), Count, Speed / ModelSpeed, 1.0f, 1.0f, 1.0f, 0, Rate, 1);
		All.insert(All.end(), Stretched.begin(), Stretched.begin() + Count);

		if (bPlay)
		{
			CAudioPlayer::SChunk Chunk;
			Chunk.Id = ++Id;
			Chunk.SampleRate = Rate;
			Chunk.ModelSpeed = ModelSpeed;
			Chunk.Pcm = std::move(Pcm);
			Player.Enqueue(std::move(Chunk));
			if (!Player.Poll())
			{
				fprintf(stderr, "%s\n", Player.LastError().c_str());
				return 1;
			}
		}
	}

	fprintf(stderr, "total: %.2fs of speech synthesized in %.2fs (%.1fx real time), %.2fs after stretching to %.0f%%\n",
		AudioSeconds, SynthSeconds, SynthSeconds > 0 ? AudioSeconds / SynthSeconds : 0, (double)All.size() / Rate, Speed * 100);

	if (Out != "-")
		WriteWav(Out, All, Rate);

	if (bPlay)
	{
		Player.SetEndOfStream();
		auto Start = std::chrono::steady_clock::now();
		while (!Player.IsDrained())
		{
			if (!Player.Poll())
			{
				fprintf(stderr, "%s\n", Player.LastError().c_str());
				return 1;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
			if (std::chrono::steady_clock::now() - Start > std::chrono::seconds(120))
			{
				fprintf(stderr, "playback did not finish\n");
				return 1;
			}
		}
		fprintf(stderr, "played in %.2fs\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count());
	}
	return 0;
}
