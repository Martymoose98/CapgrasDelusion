#include "wwise/CAkSinkXAudio2.h"

#include <climits>

#include "capgras/Log.h"

bool CAkSinkXAudio2::Start(void)
{
    WAVEFORMATEX Format = {};
    Format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    Format.nChannels = static_cast<WORD>(kAkOutputChannels);
    Format.nSamplesPerSec = kAkSampleRate;
    Format.wBitsPerSample = sizeof(float) * CHAR_BIT;
    Format.nBlockAlign = static_cast<WORD>(sizeof(float) * kAkOutputChannels);
    Format.nAvgBytesPerSec = Format.nSamplesPerSec * Format.nBlockAlign;

    m_hBufferFree = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HRESULT Result = XAudio2Create(&m_Device, 0, XAUDIO2_DEFAULT_PROCESSOR);

    if (SUCCEEDED(Result))
    {
        Result = m_Device->CreateMasteringVoice(&m_pMaster);
    }

    if (SUCCEEDED(Result))
    {
        Result = m_Device->CreateSourceVoice(&m_pVoice, &Format, XAUDIO2_VOICE_NOSRC, XAUDIO2_DEFAULT_FREQ_RATIO, this);
    }

    // The device may want another rate than the game's; then the voice has to be allowed to convert.
    if (Result == XAUDIO2_E_INVALID_CALL)
    {
        Result = m_Device->CreateSourceVoice(&m_pVoice, &Format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, this);
    }

    if (FAILED(Result) || m_hBufferFree == nullptr)
    {
        capgras::Log("no sound: the device answers 0x%08lX", Result);
        Stop();
        return false;
    }

    m_pVoice->Start();

    return true;
}

bool CAkSinkXAudio2::WaitForRoom(uint32_t Milliseconds)
{
    XAUDIO2_VOICE_STATE State = {};
    m_pVoice->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);

    if (State.BuffersQueued < kBufferCount)
    {
        return true;
    }

    WaitForSingleObject(m_hBufferFree, Milliseconds);
    m_pVoice->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);

    return State.BuffersQueued < kBufferCount;
}

void CAkSinkXAudio2::Submit(const std::vector<float>& Samples)
{
    // The device reads from it until it is played, so each has its own.
    std::vector<float>& Kept = m_Buffers[m_NextBuffer];
    m_NextBuffer = (m_NextBuffer + 1) % kBufferCount;
    Kept = Samples;

    XAUDIO2_BUFFER Buffer = {};
    Buffer.AudioBytes = static_cast<UINT32>(Kept.size() * sizeof(float));
    Buffer.pAudioData = reinterpret_cast<const BYTE*>(Kept.data());
    m_pVoice->SubmitSourceBuffer(&Buffer);
}

void CAkSinkXAudio2::Stop(void)
{
    if (m_pVoice != nullptr)
    {
        m_pVoice->DestroyVoice(); // waits for its callbacks
        m_pVoice = nullptr;
    }

    if (m_pMaster != nullptr)
    {
        m_pMaster->DestroyVoice();
        m_pMaster = nullptr;
    }

    m_Device.Reset();

    if (m_hBufferFree != nullptr)
    {
        CloseHandle(m_hBufferFree);
        m_hBufferFree = nullptr;
    }
}
