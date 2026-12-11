#pragma once

#include "state.h"

void InitSoundEngine();
void PlayTapFeedback(const AppSettings& settings, long long prevCount, long long newCount);
