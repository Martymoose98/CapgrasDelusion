#include "wwise/CAkMediaCache.h"

#include <Windows.h>

#include "capgras/Log.h"
#include "wwise/AkTypes.h"

static constexpr uint32_t kVorbisPlugin = 0x00040001;

/** @brief A .wem file in memory. */
class CAkMediaCache::File final : public AkMedia
{
public:
    explicit File(const AkVorbisCodebookMgr& Codebooks) noexcept : m_Codebooks(Codebooks) {}

    void SetBytes(std::vector<uint8_t> Bytes)
    {
        m_Bytes = std::make_shared<const std::vector<uint8_t>>(std::move(Bytes));
        SetReady();
    }

    std::unique_ptr<AkSampleReader> Open(void) const override
    {
        return !m_Bytes->empty() ? AkVorbisReader::Open(m_Bytes, m_Codebooks) : nullptr;
    }

private:
    const AkVorbisCodebookMgr& m_Codebooks;
    std::shared_ptr<const std::vector<uint8_t>> m_Bytes;
};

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
    std::weak_ptr<File>& Known = m_Files[Source.m_SourceId];

    if (std::shared_ptr<File> Loaded = Known.lock())
    {
        return Loaded;
    }

    auto Loaded = std::make_shared<File>(m_Codebooks);
    Known = Loaded;

    if (!Source.m_bStreamed)
    {
        m_Kept[Source.m_SourceId] = Loaded;
    }

    Job Work{ Source, Loaded };

    if (!m_Thread.joinable())
    {
        Load(Work);

        return Loaded;
    }

    {
        const std::lock_guard Lock(m_Mutex);
        m_Jobs.push_back(std::move(Work));
    }

    m_HasWork.notify_one();

    return Loaded;
}

void CAkMediaCache::Run(void)
{
    SetThreadDescription(GetCurrentThread(), L"AK::Loader");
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
        Load(Work);
        Lock.lock();
    }
}

void CAkMediaCache::Load(const Job& Work)
{
    const bool IsKnown = Work.m_Source.m_PluginId == kVorbisPlugin;
    std::vector<uint8_t> Bytes = IsKnown ? m_Banks.ReadMedia(Work.m_Source) : std::vector<uint8_t>();

    if (Bytes.empty())
    {
        capgras::Log("sound: there is no file %u, or of a kind that is not known", Work.m_Source.m_SourceId);
    }

    Work.m_File->SetBytes(std::move(Bytes));
}
