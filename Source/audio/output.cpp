#if defined(XBE_UWP)
#include "audio/audio.h"
#include <windows.h>
#include <xaudio2.h>
#include <array>
#include <atomic>
#include <thread>
#include <chrono>
#include <mutex>
#include <utility>

namespace audio {
namespace {
constexpr unsigned frames = kRate / 100;
std::atomic<long> error{S_OK};
std::atomic<bool> enabled{false};
struct Device {
    IXAudio2* engine{};
    IXAudio2MasteringVoice* master{};
    IXAudio2SourceVoice* voice{};
    std::array<std::array<float,frames*2>,4> slots{};
    ~Device() {
        if (voice) voice->DestroyVoice();
        if (master) master->DestroyVoice();
        if (engine) engine->Release();
    }
    HRESULT open() {
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        format.nChannels = 2;
        format.nSamplesPerSec = kRate;
        format.wBitsPerSample = 32;
        format.nBlockAlign = 8;
        format.nAvgBytesPerSec = kRate*8;
        HRESULT hr = XAudio2Create(&engine,0,XAUDIO2_DEFAULT_PROCESSOR);
        if (SUCCEEDED(hr)) hr = engine->CreateMasteringVoice(&master);
        if (SUCCEEDED(hr)) hr = engine->CreateSourceVoice(&voice,&format);
        return hr;
    }
};
struct Output {
    std::mutex lock;
    std::thread worker;
    std::atomic<bool> quit{false};
    void stop() {
        quit = true;
        if (worker.joinable()) worker.join();
    }
    ~Output() { stop(); }
    HRESULT play(const std::function<void(float*,uint32_t)>& render) {
        Device d;
        HRESULT hr = d.open();
        if (FAILED(hr)) return hr;
        unsigned slot = 0;
        bool playing = false;
        while (!quit) {
            const bool run = enabled.load();
            if (playing != run) {
                hr = run ? d.voice->Start() : d.voice->Stop();
                if (FAILED(hr)) return hr;
                playing = run;
            }
            XAUDIO2_VOICE_STATE state{};
            d.voice->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
            if (!playing || state.BuffersQueued >= 3) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }
            auto& data = d.slots[slot];
            render(data.data(),frames);
            XAUDIO2_BUFFER b{};
            b.AudioBytes = UINT32(sizeof(data));
            b.pAudioData = reinterpret_cast<const BYTE*>(data.data());
            hr = d.voice->SubmitSourceBuffer(&b);
            if (FAILED(hr)) return hr;
            slot = (slot + 1) % 4;
        }
        return S_OK;
    }
} output;
}
void StartOutput(std::function<void(float*,uint32_t)> render) {
    std::lock_guard guard(output.lock);
    output.stop();
    if (!render) { error = E_INVALIDARG; return; }
    error = S_OK;
    output.quit = false;
    output.worker = std::thread([render=std::move(render)] {
        HRESULT hr = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if (FAILED(hr)) { error = hr; return; }
        try { error = output.play(render); } catch (...) { error = E_FAIL; }
        CoUninitialize();
    });
}
void SetOutputActive(bool active) { enabled = active; }
void StopOutput() { std::lock_guard guard(output.lock); output.stop(); }
long OutputError() { return error.load(); }
}
#endif
