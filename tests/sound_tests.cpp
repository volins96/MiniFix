// SPDX-License-Identifier: GPL-3.0-only
// Reads sound files the way the settings page does.
#include <cstdint>
#include <cstring>
#include <string>

#include "../src/platform/sound.h"
#include "../src/platform/system.h"
#include "beep_mp3.h"
#include "check.h"

using namespace mf;

static uint32_t u32(const std::string& s, size_t at) {
    uint32_t v = 0;
    if (at + 4 <= s.size()) std::memcpy(&v, s.data() + at, 4);
    return v;
}

int wmain() {
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    std::wstring in = std::wstring(temp) + L"minifix-sound-in", out = std::wstring(temp) + L"minifix-sound-out.wav";
    std::string wav;

    // 12 seconds, 8000 Hz, mono, 16 bit: the first ten are kept.
    const unsigned char header[] = {'R', 'I', 'F', 'F', 0x24, 0xEE, 2, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                                    0x40, 0x1F, 0, 0, 0x80, 0x3E, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0xEE, 2, 0};
    std::string longOne(reinterpret_cast<const char*>(header), sizeof header);
    longOne.resize(sizeof header + 192000, 'x');
    CHECK(writeFile(in, longOne) && importSound(in, out) && readFile(out, wav));
    CHECK(wav.size() == 44 + 160000 && u32(wav, 40) == 160000 && u32(wav, 24) == 8000 && u32(wav, 4) == wav.size() - 8);
    CHECK(importSound(out, out));  // choosing the copy itself

    // Damaged files must not replace the sound.
    for (const std::string& bad : {std::string(), std::string("not a sound"), longOne.substr(0, 30), longOne.substr(0, 44)}) {
        CHECK(writeFile(in, bad) && !importSound(in, out));
        CHECK(readFile(out, wav) && wav.size() == 44 + 160000);
    }

    HMODULE decoder = LoadLibraryW(L"mfreadwrite.dll");
    std::printf("decoder of Windows: %s\n", decoder ? "yes" : "missing");
    std::wstring mp3 = in + L".mp3";
    CHECK(writeFile(mp3, std::string(reinterpret_cast<const char*>(kBeepMp3), sizeof kBeepMp3)));
    bool ok = importSound(mp3, out) && readFile(out, wav);
    CHECK(ok || !decoder);
    if (ok) {
        double seconds = u32(wav, 28) ? static_cast<double>(u32(wav, 40)) / u32(wav, 28) : 0;
        std::printf("MP3: %u Hz, %.2f s\n", u32(wav, 24), seconds);
        CHECK(u32(wav, 24) == 22050 && seconds > 0.25 && seconds < 0.5);
    }
    for (const std::wstring& f : {in, mp3, out}) DeleteFileW(f.c_str());
    return testResult();
}
