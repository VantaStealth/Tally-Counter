#include "sound.h"
#include <mmsystem.h>
#include <vector>
#include <cmath>
#include <cstdint>

static std::vector<uint8_t> g_tickWav;
static std::vector<uint8_t> g_woodWav;
static std::vector<uint8_t> g_crystalWav;
static std::vector<uint8_t> g_milestoneWav;

static std::vector<uint8_t> BuildToneWav(double freq1, double freq2, int durationMs, double amplitude, bool woodDrop = false) {
    const int sampleRate = 22050;
    const int numSamples = (sampleRate * durationMs) / 1000;
    const int dataSize = numSamples * 2;
    const int fileSize = 44 + dataSize;

    std::vector<uint8_t> buf(fileSize, 0);
    auto writeU32 = [&](int offset, uint32_t v) {
        buf[offset]     = (uint8_t)(v & 0xFF);
        buf[offset + 1] = (uint8_t)((v >> 8) & 0xFF);
        buf[offset + 2] = (uint8_t)((v >> 16) & 0xFF);
        buf[offset + 3] = (uint8_t)((v >> 24) & 0xFF);
    };
    auto writeU16 = [&](int offset, uint16_t v) {
        buf[offset]     = (uint8_t)(v & 0xFF);
        buf[offset + 1] = (uint8_t)((v >> 8) & 0xFF);
    };

    buf[0] = 'R'; buf[1] = 'I'; buf[2] = 'F'; buf[3] = 'F';
    writeU32(4, fileSize - 8);
    buf[8] = 'W'; buf[9] = 'A'; buf[10] = 'V'; buf[11] = 'E';
    buf[12] = 'f'; buf[13] = 'm'; buf[14] = 't'; buf[15] = ' ';
    writeU32(16, 16);
    writeU16(20, 1);
    writeU16(22, 1);
    writeU32(24, sampleRate);
    writeU32(28, sampleRate * 2);
    writeU16(32, 2);
    writeU16(34, 16);
    buf[36] = 'd'; buf[37] = 'a'; buf[38] = 't'; buf[39] = 'a';
    writeU32(40, dataSize);

    const double twoPi = 6.283185307179586;
    for (int i = 0; i < numSamples; ++i) {
        double t = (double)i / sampleRate;
        double progress = (double)i / numSamples;
        double env = (1.0 - progress);
        env = env * env * (woodDrop ? env : 1.0);
        double freq = woodDrop ? (freq1 * (1.0 - 0.45 * progress)) : ((freq2 > 0 && progress > 0.45) ? freq2 : freq1);
        double sample = std::sin(twoPi * freq * t) * env * amplitude;
        int16_t pcm = (int16_t)(sample * 32767.0);
        buf[44 + i * 2]     = (uint8_t)(pcm & 0xFF);
        buf[44 + i * 2 + 1] = (uint8_t)((pcm >> 8) & 0xFF);
    }
    return buf;
}

void InitSoundEngine() {
    if (g_tickWav.empty())    g_tickWav = BuildToneWav(920.0, 0.0, 20, 0.25);
    if (g_woodWav.empty())    g_woodWav = BuildToneWav(480.0, 0.0, 28, 0.34, true);
    if (g_crystalWav.empty()) g_crystalWav = BuildToneWav(1320.0, 1760.0, 42, 0.22);
    if (g_milestoneWav.empty()) g_milestoneWav = BuildToneWav(660.0, 990.0, 155, 0.35);
}

void PlayTapFeedback(const AppSettings& settings, long long prevCount, long long newCount) {
    if (newCount <= prevCount) return;

    bool hit100 = settings.milestone100 && (newCount / 100 > prevCount / 100);
    bool hit50 = settings.milestone50 && (newCount / 50 > prevCount / 50);

    if (hit100 || hit50) {
        if (!settings.customMilestoneWav.empty() &&
            GetFileAttributesW(settings.customMilestoneWav.c_str()) != INVALID_FILE_ATTRIBUTES) {
            PlaySoundW(settings.customMilestoneWav.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
            return;
        }
        if (!g_milestoneWav.empty()) {
            PlaySoundW((LPCWSTR)g_milestoneWav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
            return;
        }
    }

    switch (settings.tapSound) {
        case SoundMode::Off:
            break;
        case SoundMode::SoftTick:
            if (!g_tickWav.empty())
                PlaySoundW((LPCWSTR)g_tickWav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
            break;
        case SoundMode::WoodenClick:
            if (!g_woodWav.empty())
                PlaySoundW((LPCWSTR)g_woodWav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
            break;
        case SoundMode::CrystalPop:
            if (!g_crystalWav.empty())
                PlaySoundW((LPCWSTR)g_crystalWav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
            break;
        case SoundMode::SystemBeep:
            MessageBeep(MB_OK);
            break;
        case SoundMode::CustomWav:
            if (!settings.customTapWav.empty() &&
                GetFileAttributesW(settings.customTapWav.c_str()) != INVALID_FILE_ATTRIBUTES) {
                PlaySoundW(settings.customTapWav.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
            }
            break;
    }
}
