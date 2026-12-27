/*
 * LegacyClonk
 *
 * Copyright (c) 2017-2024, The LegacyClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */

#include "C4Application.h"
#include "C4AudioSystemSdl.h"
#include "C4Config.h"
#include "C4Log.h"

#include "StdHelpers.h"
#include "StdSdlSubSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <stdexcept>
#include <optional>
#include <span>
#include <vector>

#include <SDL_mixer.h>

class C4AudioSystemSdl : public C4AudioSystem
{
public:
	C4AudioSystemSdl(int maxChannels, bool preferLinearResampling);
	~C4AudioSystemSdl() noexcept override;

	void FadeOutMusic(std::int32_t ms) override;
	bool IsMusicPlaying() const override;
	void PlayMusic(const MusicFile *const music, bool loop) override;
	void SetMusicVolume(float volume) override;
	void StopMusic() override;
	void UnpauseMusic() override;

private:
	static constexpr int Frequency = 44100;
	static constexpr Uint16 Format = AUDIO_S16SYS;
	static constexpr int NumChannels = 2;
	static constexpr int InvalidChannel{-1};

	// Smart pointers for SDL_mixer objects
	using SDLMixChunkUniquePtr = C4DeleterFunctionUniquePtr<Mix_FreeChunk>;
	using SDLMixMusicUniquePtr = C4DeleterFunctionUniquePtr<Mix_FreeMusic>;

	std::optional<StdSdlSubSystem> system;

	// Of the opened device. Mobile devices usually don't run at the requested frequency.
	std::uint32_t bytesPerSecond;

	static void SetPlatformHints();
	static int SDLCALL PauseInBackground(void *, SDL_Event *event);
	static void SetPaused(bool paused);

	static void ThrowIfFailed(const char *funcName, bool failed, std::string_view errorMessage = {});

	template <typename T>
	using SampleLoadFunc = T *(*)(SDL_RWops *, int);

	template <typename T>
	static T *LoadSampleCheckMpegLayer3Header(SampleLoadFunc<T> loadFunc, const char *funcName, const void *buf, const std::size_t size);

public:

	class MusicFileSdl : public MusicFile
	{
	public:
		MusicFileSdl(const void *buf, std::size_t size);

	private:
		SDLMixMusicUniquePtr sample;

		friend class C4AudioSystemSdl;
	};

	MusicFile *CreateMusicFile(const void *buf, std::size_t size) override { return new MusicFileSdl{buf, size}; }

	class SoundFileSdl;

	class SoundChannelSdl : public SoundChannel
	{
	public:
		// Plays sound file. If supported by audio library, playback starts paused.
		SoundChannelSdl(const SoundFileSdl *const sound, bool loop);
		~SoundChannelSdl() override;

	public:
		bool IsPlaying() const override;
		void SetPosition(std::uint32_t ms) override;
		void SetVolumeAndPan(float volume, float pan) override;
		void Unpause() override;
		int GetChannelId() const { return channel; }
		void ClearChannelId() { channel = InvalidChannel; }

	private:
		int channel;
	};

	SoundChannel *CreateSoundChannel(const SoundFile *const sound, bool loop) override
	{
		const auto channel = new SoundChannelSdl{static_cast<const SoundFileSdl *>(sound), loop};
		// SDL_mixer has reused the channel of a sound that has ended
		auto &owner = playingChannels[channel->GetChannelId()];
		if (owner) owner->ClearChannelId();
		owner = channel;
		return channel;
	}

	class SoundFileSdl : public SoundFile
	{
	public:
		SoundFileSdl(const void *buf, std::size_t size, std::uint32_t bytesPerSecond);

	public:
		std::uint32_t GetDuration() const override;

	private:
		const SDLMixChunkUniquePtr sample;
		const std::uint32_t duration;

		friend class C4AudioSystemSdl;
	};

	virtual SoundFile *CreateSoundFile(const void *buf, std::size_t size) override { return new SoundFileSdl{buf, size, bytesPerSecond}; }

private:
	// The latest sound of each channel, which may have ended. Only used by the main thread.
	std::vector<SoundChannelSdl *> playingChannels;

	static inline C4AudioSystemSdl *instance{nullptr};
};

// this is used instead of MIX_MAX_VOLUME, because MIX_MAX_VOLUME is very loud and easily leads to clipping
// the lower volume gives more headroom until clipping occurs
// the selected volume is chosen to be similar to FMod's original volume
static constexpr auto MaximumMusicVolume = 80;

// higher than MaximumMusicVolume to compensate for lower maximum panning volume
static constexpr auto MaximumSoundVolume = 100;

C4AudioSystemSdl::C4AudioSystemSdl(const int maxChannels, const bool preferLinearResampling)
{
	assert(!instance);
	instance = this;

	auto logger = Application.LogSystem.CreateLoggerWithDifferentName(Config.Logging.AudioSystem, "C4AudioSystem");

	// Check SDL_mixer version
	SDL_version compile_version;
	MIX_VERSION(&compile_version);
	const auto link_version = Mix_Linked_Version();
	logger->info("SDL_mixer runtime version is {}.{}.{} (compiled with {}.{}.{})",
		link_version->major, link_version->minor, link_version->patch,
		compile_version.major, compile_version.minor, compile_version.patch);

	// Try to enable linear resampling if requested
	if (preferLinearResampling)
	{
		if (!SDL_SetHint(SDL_HINT_AUDIO_RESAMPLING_MODE, "linear"))
			logger->error("SDL_SetHint(SDL_HINT_AUDIO_RESAMPLING_MODE, \"linear\") failed");
	}

	SetPlatformHints();

	// Initialize SDL_mixer
	StdSdlSubSystem system{SDL_INIT_AUDIO};
	// All sounds are kept in memory in the format of the device, so don't let it choose a larger one such as float
	ThrowIfFailed("Mix_OpenAudioDevice",
		Mix_OpenAudioDevice(Frequency, Format, NumChannels, 1024, nullptr, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE) != 0);

	int frequency;
	Uint16 format;
	int channels;
	Mix_QuerySpec(&frequency, &format, &channels);

	logger->debug("SDL_mixer device spec: frequency = {} Hz, format = {}, channels = {}", frequency, format, channels);

	bytesPerSecond = frequency * (SDL_AUDIO_BITSIZE(format) / 8) * channels;

	Mix_AllocateChannels(maxChannels);
	this->system.emplace(std::move(system));
	playingChannels.resize(maxChannels);
	SDL_AddEventWatch(PauseInBackground, nullptr);
}

C4AudioSystemSdl::~C4AudioSystemSdl() noexcept
{
	SDL_DelEventWatch(PauseInBackground, nullptr);
	Mix_CloseAudio();
	Mix_Quit();
	instance = nullptr;
}

void C4AudioSystemSdl::SetPlatformHints()
{
#ifdef LC_PLATFORM_IOS
	// Follow the silent mode and leave the music of other apps alone. By default, SDL would lower its volume.
	SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, "AVAudioSessionCategoryAmbient");
#endif
#ifdef LC_PLATFORM_SAILFISH
	// The volume keys control sounds with this role; others stay at a fixed volume
	setenv("PULSE_PROP_media.role", "x-maemo", 0);
#endif
}

// SDL calls this while it adds the event, because the regular event handling may be too late:
// the system may suspend the app right afterwards.
int C4AudioSystemSdl::PauseInBackground(void *, [[maybe_unused]] SDL_Event *const event)
{
	// On Android, SDL pauses the audio device by itself
#ifndef LC_PLATFORM_ANDROID
	if (event->type == SDL_APP_DIDENTERBACKGROUND)
	{
		SetPaused(true);
	}
	else if (event->type == SDL_APP_DIDENTERFOREGROUND)
	{
		SetPaused(false);
	}
#endif
	return 0;
}

void C4AudioSystemSdl::SetPaused(const bool paused)
{
#if SDL_MIXER_VERSION_ATLEAST(2, 8, 0)
	Mix_PauseAudio(paused);
#else
	// Does not affect sounds that start while paused
	if (paused)
	{
		Mix_Pause(-1);
		Mix_PauseMusic();
	}
	else
	{
		Mix_Resume(-1);
		Mix_ResumeMusic();
	}
#endif
}

void C4AudioSystemSdl::ThrowIfFailed(const char *const funcName, const bool failed, std::string_view errorMessage)
{
	if (failed)
	{
		if (errorMessage.empty())
		{
			errorMessage = Mix_GetError();
		}

		throw std::runtime_error{std::format("SDL_mixer: {} failed: {}", funcName, errorMessage)};
	}
}

void C4AudioSystemSdl::FadeOutMusic(const std::int32_t ms)
{
	ThrowIfFailed("Mix_FadeOutMusic", Mix_FadeOutMusic(ms) != 1);
}

bool C4AudioSystemSdl::IsMusicPlaying() const
{
	return Mix_PlayingMusic() == 1;
}

void C4AudioSystemSdl::PlayMusic(const C4AudioSystem::MusicFile *const music, const bool loop)
{
	ThrowIfFailed("Mix_PlayMusic", Mix_PlayMusic(static_cast<const MusicFileSdl *>(music)->sample.get(), (loop ? -1 : 1)) == -1);
}

void C4AudioSystemSdl::SetMusicVolume(const float volume)
{
	Mix_VolumeMusic(std::lrint(volume * MaximumMusicVolume));
}

void C4AudioSystemSdl::StopMusic()
{
	Mix_HaltMusic();
}

void C4AudioSystemSdl::UnpauseMusic() { /* Not supported */ }

template <typename T>
T *C4AudioSystemSdl::LoadSampleCheckMpegLayer3Header(const SampleLoadFunc<T> loadFunc, const char *const funcName, const void *const buf, const std::size_t size)
{
	const auto direct = loadFunc(SDL_RWFromConstMem(buf, size), SDL_TRUE);
	if (direct)
	{
		return direct;
	}
	const std::string error{Mix_GetError()};

	// According to http://www.idea2ic.com/File_Formats/MPEG%20Audio%20Frame%20Header.pdf
	// Maximum possible frame size = 144 * max bit rate / min sample rate + padding
	// chosen values are limited to layer 3
	static constexpr std::size_t MaxFrameSize{144 * 320'000 / 8'000 + 1};

	const std::span data{reinterpret_cast<const std::byte *>(buf), size};
	const std::size_t limit{std::min(data.size(), MaxFrameSize)};

	for (std::size_t i{0}; i < limit - 4; ++i)
	{
		// first 8 of 11 frame sync bits
		if (data[i] != std::byte{0xFF}) continue;

		const auto byte2 = data[i + 1];
		// rest of the sync bits + check for Layer 3 (SDL_mixer only accepts layer 3)
		if ((byte2 & std::byte{0xE6}) != std::byte{0xE2}) continue;
		// MPEG version bit value 01 is reserved
		if ((byte2 & std::byte{0x18}) == std::byte{0x08}) continue;

		const auto byte3 = data[i + 2];
		// bitrate index 1111 is invalid
		if ((byte3 & std::byte{0xF0}) == std::byte{0xF0}) continue;
		// sampling rate index 11 is reserved
		if ((byte3 & std::byte{0x0C}) == std::byte{0x0C}) continue;

		const auto byte4 = data[i + 3];
		// emphasis bit value 10 is reserved
		if ((byte4 & std::byte{0x03}) == std::byte{0x02}) continue;

		// at this point there seems to be a valid MPEG frame header
		const auto sample = loadFunc(SDL_RWFromConstMem(data.data() + i, size - i), SDL_TRUE);
		if (sample)
		{
			return sample;
		}
	}

	ThrowIfFailed(funcName, true, error);
	return nullptr;
}

C4AudioSystemSdl::MusicFileSdl::MusicFileSdl(const void *const buf, const std::size_t size)
	: sample{LoadSampleCheckMpegLayer3Header(Mix_LoadMUS_RW, "Mix_LoadMUS_RW", buf, size)}
{}

C4AudioSystemSdl::SoundFileSdl::SoundFileSdl(const void *const buf, const std::size_t size, const std::uint32_t bytesPerSecond)
	: sample{LoadSampleCheckMpegLayer3Header(Mix_LoadWAV_RW, "Mix_LoadWAV_RW", buf, size)},
	duration{static_cast<std::uint32_t>(std::uint64_t{1000} * sample->alen / bytesPerSecond)}
{}

std::uint32_t C4AudioSystemSdl::SoundFileSdl::GetDuration() const
{
	return duration;
}

C4AudioSystemSdl::SoundChannelSdl::SoundChannelSdl(const SoundFileSdl *const sound, const bool loop)
	: channel{Mix_PlayChannel(-1, sound->sample.get(), (loop ? -1 : 0))}
{
	ThrowIfFailed("Mix_PlayChannel", GetChannelId() == InvalidChannel);
}

C4AudioSystemSdl::SoundChannelSdl::~SoundChannelSdl()
{
	if (channel != InvalidChannel)
	{
		Mix_HaltChannel(channel);
		instance->playingChannels[channel] = nullptr;
	}
}

bool C4AudioSystemSdl::SoundChannelSdl::IsPlaying() const
{
	return channel != InvalidChannel && Mix_Playing(channel) == 1;
}

void C4AudioSystemSdl::SoundChannelSdl::SetPosition(const std::uint32_t ms)
{
	// Not supported
}

void C4AudioSystemSdl::SoundChannelSdl::SetVolumeAndPan(const float volume, const float pan)
{
	if (channel == InvalidChannel) return;

	Mix_Volume(channel, std::lrint(volume * MaximumSoundVolume));
	const Uint8
		left  = static_cast<Uint8>(std::clamp(std::lrint((1.0f - pan) * 192.0f), 0L, 192L)),
		right = static_cast<Uint8>(std::clamp(std::lrint((1.0f + pan) * 192.0f), 0L, 192L));
	ThrowIfFailed("Mix_SetPanning", Mix_SetPanning(channel, left, right) == 0);
}

void C4AudioSystemSdl::SoundChannelSdl::Unpause() { /* Not supported */ }

C4AudioSystem *CreateC4AudioSystemSdl(int maxChannels, const bool preferLinearResampling)
{
	return new C4AudioSystemSdl{maxChannels, preferLinearResampling};
}
