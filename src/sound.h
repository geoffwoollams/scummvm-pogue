// The engines' sound, as the sound card asks for it.
#pragma once

#include "scummvm.h"

#include "backends/mixer/mixer.h"

namespace pogue {

class Sound final : public MixerManager
{
public:
  ~Sound() override;
  void init() override;
  void suspendAudio() override;
  int resumeAudio() override;

  // 0 to 100, for all of it
  static void SetVolume(int percent);
  static void Close();
};

} // namespace pogue
