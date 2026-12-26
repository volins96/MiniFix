// SPDX-License-Identifier: GPL-3.0-only
#include "sound.h"

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmsystem.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "system.h"

namespace mf {

constexpr uint32_t kMaxSeconds = 10;

struct Pcm {
    uint16_t channels = 0, bits = 0;
    uint32_t rate = 0;
    std::string data;

    uint32_t frame() const { return channels * bits / 8u; }
    size_t maxBytes() const { return static_cast<size_t>(kMaxSeconds) * rate * frame(); }
    bool valid() const { return channels >= 1 && channels <= 2 && (bits == 8 || bits == 16) && rate >= 4000 && rate <= 192000; }
};

template <class T>
static T read(const std::string& s, size_t at) {
    T v;
    std::memcpy(&v, s.data() + at, sizeof v);
    return v;
}
template <class T>
static void append(std::string& s, T v) { s.append(reinterpret_cast<const char*>(&v), sizeof v); }

// Plain WAV files need no help from Windows.
static bool readWav(const std::string& file, Pcm& out) {
    if (file.size() < 12 || file.compare(0, 4, "RIFF") != 0 || file.compare(8, 4, "WAVE") != 0) return false;
    for (size_t at = 12; at + 8 <= file.size();) {
        size_t size = read<uint32_t>(file, at + 4), body = at + 8, left = file.size() - body;
        if (file.compare(at, 4, "fmt ") == 0) {
            if (size < 16 || size > left || read<uint16_t>(file, body) != WAVE_FORMAT_PCM) return false;
            out.channels = read<uint16_t>(file, body + 2);
            out.rate = read<uint32_t>(file, body + 4);
            out.bits = read<uint16_t>(file, body + 14);
            if (!out.valid()) return false;
        } else if (file.compare(at, 4, "data") == 0) {
            if (!out.valid()) return false;
            out.data = file.substr(body, std::min({size, left, out.maxBytes()}));
            return true;
        }
        if (size > left) return false;
        at = body + size + (size & 1);
    }
    return false;
}

// Everything else is decoded by Media Foundation. It is loaded only for this
// moment, and it is missing in some editions of Windows.
static bool decode(const std::wstring& path, Pcm& out) {
    HMODULE plat = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE rw = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto get = [](HMODULE m, const char* name) { return m ? reinterpret_cast<void*>(GetProcAddress(m, name)) : nullptr; };
    auto startup = reinterpret_cast<decltype(&MFStartup)>(get(plat, "MFStartup"));
    auto shutdown = reinterpret_cast<decltype(&MFShutdown)>(get(plat, "MFShutdown"));
    auto createType = reinterpret_cast<decltype(&MFCreateMediaType)>(get(plat, "MFCreateMediaType"));
    auto createReader = reinterpret_cast<decltype(&MFCreateSourceReaderFromURL)>(get(rw, "MFCreateSourceReaderFromURL"));
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (startup && shutdown && createType && createReader && SUCCEEDED(startup(MF_VERSION, MFSTARTUP_LITE))) {
        constexpr DWORD kAudio = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
        IMFSourceReader* reader = nullptr;
        IMFMediaType *want = nullptr, *got = nullptr;
        bool ok = SUCCEEDED(createReader(path.c_str(), nullptr, &reader)) && SUCCEEDED(createType(&want)) &&
                  SUCCEEDED(want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) && SUCCEEDED(want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)) &&
                  SUCCEEDED(want->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16)) &&
                  SUCCEEDED(reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE)) &&
                  SUCCEEDED(reader->SetStreamSelection(kAudio, TRUE)) && SUCCEEDED(reader->SetCurrentMediaType(kAudio, nullptr, want)) &&
                  SUCCEEDED(reader->GetCurrentMediaType(kAudio, &got));
        if (ok) {
            UINT32 channels = 0, rate = 0, bits = 0;
            got->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels);
            got->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
            got->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
            out.channels = static_cast<uint16_t>(channels);
            out.rate = rate;
            out.bits = static_cast<uint16_t>(bits);
            ok = out.valid();
        }
        while (ok && out.data.size() < out.maxBytes()) {
            DWORD flags = 0;
            IMFSample* sample = nullptr;
            if (FAILED(reader->ReadSample(kAudio, 0, nullptr, &flags, nullptr, &sample))) break;
            IMFMediaBuffer* buffer = nullptr;
            if (sample && SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer))) {
                BYTE* p = nullptr;
                DWORD n = 0;
                if (SUCCEEDED(buffer->Lock(&p, nullptr, &n))) {
                    out.data.append(reinterpret_cast<char*>(p), n);
                    buffer->Unlock();
                }
                buffer->Release();
            }
            if (sample) sample->Release();
            if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) break;
        }
        if (got) got->Release();
        if (want) want->Release();
        if (reader) reader->Release();
        shutdown();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    if (rw) FreeLibrary(rw);
    if (plat) FreeLibrary(plat);
    return out.valid();
}

bool importSound(const std::wstring& from, const std::wstring& to) {
    std::string file;
    Pcm pcm;
    if (!readFile(from, file) || !readWav(file, pcm)) {
        pcm = {};
        if (!decode(from, pcm)) return false;
    }
    size_t size = std::min(pcm.data.size(), pcm.maxBytes());
    size -= size % pcm.frame();
    if (size == 0) return false;
    std::string wav = "RIFF";
    append(wav, static_cast<uint32_t>(36 + size + (size & 1)));
    wav += "WAVEfmt ";
    append(wav, uint32_t{16});
    append(wav, uint16_t{WAVE_FORMAT_PCM});
    append(wav, pcm.channels);
    append(wav, pcm.rate);
    append(wav, pcm.rate * pcm.frame());
    append(wav, static_cast<uint16_t>(pcm.frame()));
    append(wav, pcm.bits);
    wav += "data";
    append(wav, static_cast<uint32_t>(size));
    wav.append(pcm.data, 0, size);
    if (size & 1) wav += '\0';
    PlaySoundW(nullptr, nullptr, 0);  // the old file may still be playing
    return writeFile(to, wav);
}

void playSound(const std::wstring& path, int resource) {
    if (!path.empty() && PlaySoundW(path.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT)) return;
    PlaySoundW(MAKEINTRESOURCEW(resource), GetModuleHandleW(nullptr), SND_RESOURCE | SND_ASYNC | SND_NODEFAULT);
}

}  // namespace mf
