#pragma once

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

#include "wwise/AkMedia.h"
#include "wwise/AkVorbisDecoder.h"
#include "wwise/CAkBankMgr.h"

/**
 * @brief Reads sound files into memory on a thread of its own. What was in a bank stays; what was streamed goes when nobody plays it.
 *
 * Differs from retail on purpose: there the bank's files are loaded with the bank, and long files are read piece by piece while they play
 * (0x140A20D70 and its neighbours). Ours has a whole file in memory while it is heard.
 */
class CAkMediaCache
{
public:
    CAkMediaCache(CAkBankMgr& Banks, const AkVorbisCodebookMgr& Codebooks) noexcept : m_Banks(Banks), m_Codebooks(Codebooks) {}
    ~CAkMediaCache(void) { Stop(); }

    CAkMediaCache(const CAkMediaCache&) = delete;
    CAkMediaCache& operator=(const CAkMediaCache&) = delete;

    /** @brief Without this, Get reads the file before it returns. */
    void StartThread(void);
    void Stop(void);

    std::shared_ptr<const AkMedia> Get(const AkBankSourceData& Source);

private:
    class File;

    struct Job
    {
        AkBankSourceData m_Source;
        std::shared_ptr<File> m_File;
    };

    void Run(void);
    void Load(const Job& Work);

    CAkBankMgr& m_Banks;
    const AkVorbisCodebookMgr& m_Codebooks;

    // By source; only the engine's thread looks.
    std::unordered_map<uint32_t, std::weak_ptr<File>> m_Files;
    std::unordered_map<uint32_t, std::shared_ptr<File>> m_Kept;

    std::thread m_Thread;
    std::mutex m_Mutex;
    std::condition_variable m_HasWork;
    std::deque<Job> m_Jobs;
    bool m_bIsEnding = false;
};
