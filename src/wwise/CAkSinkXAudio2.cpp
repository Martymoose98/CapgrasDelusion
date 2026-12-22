#include "wwise/CAkSinkXAudio2.h"

#include "capgras/Log.h"
#include "wwise/CAkLEngine.h"

bool CAkSinkXAudio2::Start(CAkLEngine& Engine)
{
    WAVEFORMATEX Format = {};
    Format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    Format.nChannels = static_cast<WORD>(kAkOutputChannels);
    Format.nSamplesPerSec = kAkSampleRate;
    Format.wBitsPerSample = sizeof(float) * CHAR_BIT;
    Format.nBlockAlign = static_cast<WORD>(sizeof(float) * kAkOutputChannels);
    Format.nAvgBytesPerSec = Format.nSamplesPerSec * Format.nBlockAlign;

    m_pEngine = &Engine;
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

    m_bIsRunning = true;
    m_Thread = std::thread(&CAkSinkXAudio2::Run, this);

    return true;
}

void CAkSinkXAudio2::Run(void)
{
    SetThreadDescription(GetCurrentThread(), L"AK::Sink");
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    m_pVoice->Start();

    for (uint32_t Index = 0; m_bIsRunning; Index = (Index + 1) % kBufferCount)
    {
        XAUDIO2_VOICE_STATE State = {};
        m_pVoice->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);

        while (m_bIsRunning && State.BuffersQueued >= kBufferCount)
        {
            WaitForSingleObject(m_hBufferFree, INFINITE);
            m_pVoice->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        }

        std::vector<float>& Samples = m_Buffers[Index];
        Samples.resize(size_t{ kFramesPerBuffer } * kAkOutputChannels);
        m_pEngine->Render(Samples.data(), kFramesPerBuffer);

        XAUDIO2_BUFFER Buffer = {};
        Buffer.AudioBytes = static_cast<UINT32>(Samples.size() * sizeof(float));
        Buffer.pAudioData = reinterpret_cast<const BYTE*>(Samples.data());
        m_pVoice->SubmitSourceBuffer(&Buffer);
    }
}

void CAkSinkXAudio2::Stop(void)
{
    m_bIsRunning = false;

    if (m_Thread.joinable())
    {
        SetEvent(m_hBufferFree);
        m_Thread.join();
    }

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
