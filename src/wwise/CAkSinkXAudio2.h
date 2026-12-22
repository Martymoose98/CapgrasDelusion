#pragma once

#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include <Windows.h>
#include <wrl/client.h>
#include <xaudio2.h>

class CAkLEngine;

/** @brief The way to the speakers: a thread that keeps a few buffers ahead of the device. After Wwise's class of that name. */
class CAkSinkXAudio2 final : private IXAudio2VoiceCallback
{
public:
    CAkSinkXAudio2(void) = default;
    ~CAkSinkXAudio2(void) { Stop(); }

    CAkSinkXAudio2(const CAkSinkXAudio2&) = delete;
    CAkSinkXAudio2& operator=(const CAkSinkXAudio2&) = delete;

    /** @brief False with a line in the log when there is no device; the game is silent then. */
    bool Start(CAkLEngine& Engine);
    void Stop(void);

private:
    static constexpr uint32_t kFramesPerBuffer = 512; // the engine's own step at 48 kHz (inferred from its version)
    static constexpr uint32_t kBufferCount = 4;

    void Run(void);

    STDMETHOD_(void, OnBufferEnd)(void*) override { SetEvent(m_hBufferFree); }
    STDMETHOD_(void, OnVoiceProcessingPassStart)(UINT32) override {}
    STDMETHOD_(void, OnVoiceProcessingPassEnd)(void) override {}
    STDMETHOD_(void, OnStreamEnd)(void) override {}
    STDMETHOD_(void, OnBufferStart)(void*) override {}
    STDMETHOD_(void, OnLoopEnd)(void*) override {}
    STDMETHOD_(void, OnVoiceError)(void*, HRESULT) override {}

    CAkLEngine* m_pEngine = nullptr;
    Microsoft::WRL::ComPtr<IXAudio2> m_Device;
    IXAudio2MasteringVoice* m_pMaster = nullptr;
    IXAudio2SourceVoice* m_pVoice = nullptr;
    HANDLE m_hBufferFree = nullptr;
    std::vector<float> m_Buffers[kBufferCount];
    std::atomic<bool> m_bIsRunning = false;
    std::thread m_Thread;
};
