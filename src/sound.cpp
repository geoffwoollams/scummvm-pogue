#include "sound.h"

#include "common.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <vector>

namespace pogue {

namespace {

constexpr int RATE = 44100, FRAME = 4; // bytes: two channels of 16 bits
SDL_AudioStream* s_stream;

void Give(void* mixer, SDL_AudioStream* stream, int wanted, int)
{
  static std::vector<uint8_t> samples(4096 * FRAME);
  while (wanted > 0)
  {
    const int size = std::min((wanted + FRAME - 1) / FRAME * FRAME, int(samples.size()));
    static_cast<Audio::MixerImpl*>(mixer)->mixCallback(samples.data(), uint(size));
    SDL_PutAudioStreamData(stream, samples.data(), size);
    wanted -= size;
  }
}

} // namespace

void Sound::init()
{
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024");
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "game");
  const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, RATE};
  _mixer = new Audio::MixerImpl(RATE, true, 1024);
  const auto open = [&] {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)) s_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, Give, _mixer);
    return s_stream != nullptr;
  };
  if (!open())
  {
    // The games wait for their sounds to end, so something has to take them
    Log("warning no sound: %s", SDL_GetError());
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
    open();
  }
  _mixer->setReady(true);
  if (s_stream) SDL_ResumeAudioStreamDevice(s_stream);
}

Sound::~Sound() { Close(); }

void Sound::Close()
{
  if (s_stream) SDL_DestroyAudioStream(s_stream);
  s_stream = nullptr;
}

void Sound::suspendAudio()
{
  if (s_stream) SDL_PauseAudioStreamDevice(s_stream);
  _audioSuspended = true;
}

int Sound::resumeAudio()
{
  if (!_audioSuspended) return -2;
  if (s_stream) SDL_ResumeAudioStreamDevice(s_stream);
  _audioSuspended = false;
  return 0;
}

void Sound::SetVolume(int percent)
{
  // Ears hear in proportions: half way is a quarter of the strength
  const float part = float(percent) / 100;
  if (s_stream) SDL_SetAudioStreamGain(s_stream, part * part);
}

} // namespace pogue
