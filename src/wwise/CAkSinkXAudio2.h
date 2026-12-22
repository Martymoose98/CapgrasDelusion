#pragma once

#include <cstdint>
#include <vector>

#include <Windows.h>
#include <wrl/client.h>
#include <xaudio2.h>

#include "wwise/AkTypes.h"

/** @brief The way to the speakers: a few buffers ahead of the device, filled by the engine's thread. After Wwise's class of that name. */
class CAkSinkXAudio2 final : private IXAudio2VoiceCallback
{
public:
    CAkSinkXAudio2(void) = default;
    ~CAkSinkXAudio2(void) { Stop(); }

    CAkSinkXAudio2(const CAkSinkXAudio2&) = delete;
    CAkSinkXAudio2& operator=(const CAkSinkXAudio2&) = delete;

    /** @brief False with a line in the log when there is no device; the game is silent then. */
    bool Start(void);
    void Stop(void);

    /** @brief True as soon as another buffer can be taken; false when the time is up. */
    bool WaitForRoom(uint32_t Milliseconds);

    /** @brief kAkFramesPerTick frames of two channels. Only after WaitForRoom has said yes. */
    void Submit(const std::vector<float>& Samples);

private:
    static constexpr uint32_t kBufferCount = 4; // 0x1409ADD80 (read)

    STDMETHOD_(void, OnBufferEnd)(void*) override { SetEvent(m_hBufferFree); }
    STDMETHOD_(void, OnVoiceProcessingPassStart)(UINT32) override {}
    STDMETHOD_(void, OnVoiceProcessingPassEnd)(void) override {}
    STDMETHOD_(void, OnStreamEnd)(void) override {}
    STDMETHOD_(void, OnBufferStart)(void*) override {}
    STDMETHOD_(void, OnLoopEnd)(void*) override {}
    STDMETHOD_(void, OnVoiceError)(void*, HRESULT) override {}

    Microsoft::WRL::ComPtr<IXAudio2> m_Device;
    IXAudio2MasteringVoice* m_pMaster = nullptr;
    IXAudio2SourceVoice* m_pVoice = nullptr;
    HANDLE m_hBufferFree = nullptr;
    std::vector<float> m_Buffers[kBufferCount];
    uint32_t m_NextBuffer = 0;
};
