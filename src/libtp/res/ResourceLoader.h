#pragma once

#include <array>
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "libtp/res/AssetArchiveContainer.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/thread/Thread.h"

namespace tp::res
{

/** @brief What was brought since the start, and for how long the threads worked on it. Ours. */
struct LoadTimes
{
    uint32_t m_PackCount = 0;
    uint64_t m_Bytes = 0;         // unpacked
    double m_ReadSeconds = 0.0;
    double m_UnpackSeconds = 0.0;
    double m_CreateSeconds = 0.0; // taking the packs apart
    double m_SetupSeconds = 0.0;  // on "ResSetup": most of it goes to the GPU

    /** @brief What has come since then. */
    LoadTimes operator-(const LoadTimes& Before) const noexcept;
};

/** @brief A thread that does jobs in the order they come. Ours; retail has the same loop in each of its threads. */
class JobThread
{
public:
    ~JobThread(void) { Stop(); }

    bool Start(const char* Name);
    void Push(std::function<void(void)> Job);

    /** @brief Finishes the jobs that are there and ends the thread. */
    void Stop(void);

private:
    static void ThreadEntry(void* Argument);
    void ThreadMain(void);

    thread::Mutex m_Lock;
    thread::ConditionVariable m_Wake;
    std::deque<std::function<void(void)>> m_Jobs;
    bool m_bStopping = false;
    bool m_bRunning = false;
    thread::Thread m_Thread;
};

/**
 * @brief Brings PACKs from the archives to "Ready" on three threads of its own, together with the packs they depend on. Class name
 * and virtual functions from RTTI, the threads' names from its constructor 0x14086D010. Retail unpacks on further threads
 * ("ResDecompress"); ours unpacks on "ResLoad".
 */
class ResourceLoader final : public IResourceLoader
{
public:
    ResourceLoader(void) = default;
    ~ResourceLoader(void);

    /**
     * @brief Opens the base game's archives and starts the threads. 0x14086D010 (its calls are read, the decompiler fails on it).
     * @param LooseFolder is looked in before the archives, a developer's folder of single files.
     */
    bool Initialize(const ResourceFactory& Factory, const char* DataFolder, const char* LooseFolder, std::string& Error);

    /** @brief Ends the threads and releases every pack, whoever still holds it. */
    void Finalize(void);

    /** @brief The pack called Name, on its way if it was not there. 0x14086D5B0 with 0x14086D5E0 (read). */
    fnd::SharedHandle<ResourcePack> Load(const fnd::HashTextPtr& Name) override;

    /** @brief 0x14086DEF0 (read): the pack goes away three updates later, unless somebody asks for it again. */
    void RequestRelease(ResourcePack& Pack) override;

    /** @brief Once a frame: moves the packs that wait for something. 0x14086DFB0 (read up to the initialising, inferred after). */
    void Update(void);

    AssetArchiveContainer& GetArchives(void) noexcept { return m_Archives; }
    LoadTimes GetTimes(void);

private:
    static constexpr size_t kReleaseDelay = 3; // updates

    using PackList = std::vector<ResourcePack*>;

    void LoadPack(ResourcePack& Pack);
    bool ReadPack(ResourcePack& Pack, std::vector<uint8_t>& Bytes, std::string& Error, ReadTimes& Times);
    void FinishLoading(ResourcePack& Pack);
    bool AdvanceWaiting(ResourcePack& Pack);
    void ReleaseUnused(void);

    AssetArchiveContainer m_Archives;
    const ResourceFactory* m_pFactory = nullptr;
    std::string m_LooseFolder;

    std::mutex m_PacksLock;
    std::map<uint32_t, std::unique_ptr<ResourcePack>> m_Packs; // by the hash of the name

    std::mutex m_ListsLock;
    PackList m_Finished; // read and turned into resources, or failed
    std::array<PackList, kReleaseDelay> m_Unused;
    size_t m_UnusedIndex = 0;
    PackList m_Waiting; // for the packs they depend on; only Update touches it

    std::mutex m_TimesLock;
    LoadTimes m_Times;

    std::atomic<bool> m_bFinalizing = false;
    JobThread m_LoadThread;
    JobThread m_SetupThread;
    JobThread m_ReleaseThread;
};

} // namespace tp::res
