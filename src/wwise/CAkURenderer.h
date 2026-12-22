#pragma once

#include <memory>
#include <vector>

#include "wwise/CAkPBI.h"
#include "wwise/CAkPlayingMgr.h"

/** @brief All sounds that are playing. After Wwise's class of that name, whose list is at 0x1452293C8 (0x1409C5650, read). */
class CAkURenderer
{
public:
    explicit CAkURenderer(CAkPlayingMgr& PlayingMgr) noexcept : m_PlayingMgr(PlayingMgr) {}
    ~CAkURenderer(void) { Clear(); }

    CAkURenderer(const CAkURenderer&) = delete;
    CAkURenderer& operator=(const CAkURenderer&) = delete;

    CAkPBI& Add(std::unique_ptr<CAkPBI> Sound);

    /** @brief The sound with that number; null when it is over. */
    CAkPBI* Find(uint64_t Number) const noexcept;

    /** @brief All of them, the oldest first. */
    const std::vector<std::unique_ptr<CAkPBI>>& GetSounds(void) const noexcept { return m_Sounds; }

    /** @brief Stop, pause or resume, for what matches. */
    void Execute(const AkActionParams& Params, uint32_t Tick);

    /** @brief All that an event has started go on from there. */
    void Seek(AkPlayingId PlayingId, uint32_t Milliseconds);

    /**
     * @brief One tick of everything, into the buses.
     * @return the sounds that are over; their events do not know it yet, so that what follows can still belong to them
     */
    std::vector<std::unique_ptr<CAkPBI>> Render(CAkLEngine& Engine, uint32_t Tick, const CAkRTPCMgr& Values,
                                                const CAkListener& Listener);

    /** @brief What moves away becomes less important. Once a tick. 0x1409EAD10 (read). */
    void UpdatePriorities(uint32_t Tick, const CAkRTPCMgr& Values, const CAkListener& Listener) noexcept;

    /** @brief What becomes of a new sound where only so many are allowed. */
    enum class Admission : uint8_t
    {
        Play,
        PlayVirtual,
        Reject,
    };

    /**
     * @brief Makes room for a sound of that node, if it is important enough: the least important and then the oldest one falls silent or
     * ends. 0x1409EDE80, 0x1409C5290 and 0x1409C6070 (read).
     */
    Admission Admit(const CAkParameterNodeBase& Node, const CAkRegisteredObj* Object, float Priority, uint32_t Tick);

    /** @brief Lets virtual sounds be heard again where there is room now. Once a tick. 0x1409D5A70 (read). */
    void UpdateVirtual(void);

    /** @brief Whether anything plays below a bus. */
    bool IsPlayingIn(const CAkBus& Bus) const noexcept;

    /** @brief Ends everything at once and tells who waits for it. */
    void Clear(void);

    size_t GetCount(void) const noexcept { return m_Sounds.size(); }

private:
    /** @brief A node or a bus that only allows so many sounds. No number: everything. */
    struct Limit
    {
        AkInstanceLimit m_Limit;
        AkNodeRef m_Ref;
        const CAkRegisteredObj* m_pObject; // null for all
    };

    /** @brief All limits above a node, in the order in which they are asked. */
    static std::vector<Limit> FindLimits(const CAkParameterNodeBase& Node, const CAkRegisteredObj* Object);

    /** @brief Whether a sound is heard and counts for a limit. */
    static bool Counts(const CAkPBI& Sound, const Limit& Rule) noexcept;
    Admission Admit(const Limit& Rule, float Priority, uint32_t Tick);

    CAkPlayingMgr& m_PlayingMgr;
    std::vector<std::unique_ptr<CAkPBI>> m_Sounds;
};
