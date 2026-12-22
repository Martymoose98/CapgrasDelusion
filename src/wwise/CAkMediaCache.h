#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

#include "wwise/AkVorbisDecoder.h"
#include "wwise/CAkBankMgr.h"

/** @brief The samples of a file. They may be looked at when IsReady says so; a file that cannot be read has none. */
struct AkMedia
{
    std::atomic<bool> m_bIsReady = false;
    AkPcm m_Pcm;
};

/**
 * @brief Decodes files, each once and as a whole, on a thread of its own.
 *
 * Ours: retail decodes piece by piece while it plays. That comes with the lower engine; until then this keeps long files from holding up
 * the mix.
 */
class CAkMediaCache
{
public:
    CAkMediaCache(CAkBankMgr& Banks, const AkVorbisCodebookMgr& Codebooks) noexcept : m_Banks(Banks), m_Codebooks(Codebooks) {}
    ~CAkMediaCache(void) { Stop(); }

    CAkMediaCache(const CAkMediaCache&) = delete;
    CAkMediaCache& operator=(const CAkMediaCache&) = delete;

    /** @brief Without this, Get decodes before it returns. */
    void StartThread(void);
    void Stop(void);

    std::shared_ptr<const AkMedia> Get(const AkBankSourceData& Source);

private:
    struct Job
    {
        AkBankSourceData m_Source;
        std::shared_ptr<AkMedia> m_Media;
    };

    void Run(void);
    void Decode(const Job& Work);

    CAkBankMgr& m_Banks;
    const AkVorbisCodebookMgr& m_Codebooks;
    std::unordered_map<uint32_t, std::shared_ptr<AkMedia>> m_Media; // by source; only the engine's thread looks

    std::thread m_Thread;
    std::mutex m_Mutex;
    std::condition_variable m_HasWork;
    std::deque<Job> m_Jobs;
    bool m_bIsEnding = false;
};
