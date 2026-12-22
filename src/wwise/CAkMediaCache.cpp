#include "wwise/CAkMediaCache.h"

#include <Windows.h>

#include "capgras/Log.h"
#include "wwise/AkTypes.h"

static constexpr uint32_t kVorbisPlugin = 0x00040001;

void CAkMediaCache::StartThread(void)
{
    m_Thread = std::thread(&CAkMediaCache::Run, this);
}

void CAkMediaCache::Stop(void)
{
    if (m_Thread.joinable())
    {
        {
            const std::lock_guard Lock(m_Mutex);
            m_bIsEnding = true;
        }

        m_HasWork.notify_one();
        m_Thread.join();
    }
}

std::shared_ptr<const AkMedia> CAkMediaCache::Get(const AkBankSourceData& Source)
{
    const auto [Known, IsNew] = m_Media.try_emplace(Source.m_SourceId);

    if (!IsNew)
    {
        return Known->second;
    }

    Known->second = std::make_shared<AkMedia>();
    Job Work{ Source, Known->second };

    if (!m_Thread.joinable())
    {
        Decode(Work);

        return Known->second;
    }

    {
        const std::lock_guard Lock(m_Mutex);
        m_Jobs.push_back(std::move(Work));
    }

    m_HasWork.notify_one();

    return Known->second;
}

void CAkMediaCache::Run(void)
{
    SetThreadDescription(GetCurrentThread(), L"AK::Decoder");
    std::unique_lock Lock(m_Mutex);

    while (!m_bIsEnding)
    {
        if (m_Jobs.empty())
        {
            m_HasWork.wait(Lock);
            continue;
        }

        const Job Work = std::move(m_Jobs.front());
        m_Jobs.pop_front();
        Lock.unlock();
        Decode(Work);
        Lock.lock();
    }
}

void CAkMediaCache::Decode(const Job& Work)
{
    AkPcm& Pcm = Work.m_Media->m_Pcm;
    const std::vector<uint8_t> File = m_Banks.ReadMedia(Work.m_Source);
    const bool IsDecoded = Work.m_Source.m_PluginId == kVorbisPlugin && !File.empty() && AkDecodeVorbis(File, m_Codebooks, Pcm);

    if (IsDecoded && Pcm.m_SampleRate != kAkSampleRate)
    {
        capgras::Log("not built yet: sounds of another rate than 48 kHz");
    }

    if (!IsDecoded || Pcm.m_SampleRate != kAkSampleRate)
    {
        capgras::Log("sound: source %u cannot be played", Work.m_Source.m_SourceId);
        Pcm = {};
    }

    Work.m_Media->m_bIsReady = true;
}
