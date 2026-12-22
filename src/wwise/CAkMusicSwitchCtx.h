#pragma once

#include <list>

#include "wwise/CAkChainCtx.h"

/** @brief A child of a switch container that plays, or will. After Wwise's class CAkMusicSwitchTransition (88 bytes). */
struct AkSwitchItem
{
    std::unique_ptr<CAkMatrixAwareCtx> m_Ctx; // +8
    std::optional<int64_t> m_CutOff;          // +0x10: no segment that is entered there or later belongs to it any more
    int64_t m_PlayTime = 0;                   // +0x20
    AkMusicFade m_PlayFade;                   // +0x28
    int64_t m_StopTime = 0;                   // +0x38
    AkMusicFade m_StopFade;                   // +0x40
    bool m_bPlays = false;                    // still has to; the bits at +0x50
    bool m_bStops = false;
    bool m_bHasStop = false; // it has been told to, and may be on its way
};

class CAkMusicSwitchCtx;

/**
 * @brief A stretch of time in which one segment plays: the segment in its row, and the way there through the switch containers. After
 * Wwise's class of that name. Times are those of the uppermost container.
 */
struct CAkScheduleWindow
{
    struct Level
    {
        CAkMusicSwitchCtx* m_pCtx;
        std::list<AkSwitchItem>::iterator m_Item;
    };

    std::vector<Level> m_Levels;
    CAkChainCtx* m_pChain = nullptr; // +0x110; null when there is nothing left
    CAkChainCtx::ItemList::iterator m_Item;
    int64_t m_Duration = 0; // +0x120
    bool m_bIsLast = false; // +0x128: it does not end
    bool m_bIsNew = false;  // +0x12B: for what does not play yet, so that its first segment is meant
    size_t m_Depth = 0;     // +0x118: at which level somebody is looking

    /** @brief From a time of the container at FirstLevel to one of the row. 0x140A34CE0. */
    int64_t GetOffset(size_t FirstLevel = 0) const noexcept;

    /** @brief When the segment is entered, or the row, whichever is later. 0x140A351C0. */
    int64_t GetStart(size_t FirstLevel = 0) const noexcept;

    int32_t ToPosition(int64_t Time) const noexcept;   // 0x140A34150
    int64_t ToTime(int32_t Position) const noexcept;   // 0x140A34B90
    const CAkMusicSegment* GetSegment(void) const;     // 0x140A34F00; null for silence

    /** @brief The node above the segment. The same function. */
    const CAkParameterNodeBase* GetParentNode(void) const;

    /** @brief The first place from Time on where the segment may be left. 0x140A34D80 */
    std::optional<int64_t> FindSyncPoint(int64_t Time, const AkMusicTransitionRule& Rule) const;

    /** @brief The next segment. */
    void GoOn(void);
};

/** @brief A switch container: what a state chooses, and the way from one choice to the next. After Wwise's class of that name. */
class CAkMusicSwitchCtx final : public CAkMatrixAwareCtx
{
public:
    CAkMusicSwitchCtx(CAkMatrixSequencer& Sequencer, CAkMatrixAwareCtx* Parent, const CAkMusicSwitchCntr& Switch) noexcept
        : CAkMatrixAwareCtx(Sequencer, Parent), m_Switch(Switch), m_Active(m_Items.end())
    {
    }

    /** @brief One that is not below another begins with silence, and goes from there to what is chosen. 0x140A40710 and 0x140A427F0. */
    bool Init(void);

    CueResult Cue(const AkMusicTransitionRule* Rule, AkMusicSeek& Seek, int32_t& LookAhead, bool IsWrapped) override; // 0x140A40C80
    void Process(int64_t Time, uint32_t FrameCount, std::optional<int64_t> CutOff) override;                         // 0x140A40CA0
    void FindNextWindow(CAkScheduleWindow& Window) override;                                                          // 0x140A40500
    const CAkMusicNode* GetNode(void) const noexcept override { return &m_Switch; }
    bool CanGoOn(void) const noexcept override; // 0x140A401C0
    void OnGroupChanged(bool IsState, uint32_t GroupId, uint32_t Value) override; // 0x140A42BD0
    void OnParentSettled(void) override;                                         // 0x140A40BA0

protected:
    void OnPlayed(void) override; // 0x140A409F0
    void VisitChildren(const std::function<void(CAkMusicCtx&)>& Visit) override;

private:
    using ItemList = std::list<AkSwitchItem>;

    uint32_t Resolve(void) const noexcept;

    /** @brief Silence when there is no such node. 0x140A40320. */
    std::unique_ptr<CAkMatrixAwareCtx> CreateDestinationContext(uint32_t TargetId);

    /** @brief To what the states choose now, by the rule between it and what plays. 0x140A41280. */
    void ScheduleSwitchTransition(void);

    /** @brief The search for the place where the two meet; false when there is none, and nothing has changed. */
    bool FindTransition(std::unique_ptr<CAkMatrixAwareCtx>& Next);

    /** @brief 0x140A42300. */
    void AppendTransition(const AkMusicTransitionRule& Rule, const CAkScheduleWindow& Window, std::unique_ptr<CAkMatrixAwareCtx> Next,
                          int64_t SyncTime, int32_t LookAhead);

    /** @brief The last one stays after all: a fade that is running turns back. */
    void KeepPlaying(AkSwitchItem& Item, int64_t MaxFrames);

    /** @brief What was planned and has not begun is forgotten. */
    void RemoveAfter(ItemList::iterator Item) { m_Items.erase(std::next(Item), m_Items.end()); }

    /** @brief This one or one above it is on its way to something else. 0x140A406E0. */
    bool IsChanging(void) const noexcept;

    /** @brief 0x140A42DA0. */
    void PropagateDelayedSwitchChange(void);

    const CAkMusicSwitchCntr& m_Switch; // +0x80
    std::vector<uint32_t> m_Values;     // +0x88: of its groups
    ItemList m_Items;                   // +0x98
    ItemList::iterator m_Active;        // +0xA8: what was entered last
    bool m_bHasDelayedChange = false;   // +0xC8
};
