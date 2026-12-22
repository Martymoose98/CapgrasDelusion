#pragma once

#include <list>

#include "wwise/CAkMusicCtx.h"

/** @brief One segment in a row of them. Its positions count from the segment's entry. After Wwise's class of that name (80 bytes). */
struct CAkScheduledItem
{
    int64_t m_Time = 0;                       // +8: its entry, in the time of the row
    std::unique_ptr<CAkSegmentCtx> m_Segment; // +0x20: null at the end of the row, and once it is over
    int32_t m_PlayTime = 0;                   // +0x2C
    AkMusicFade m_PlayFade;                   // +0x30
    int32_t m_StopTime = 0;                   // +0x3C
    AkMusicFade m_StopFade;                   // +0x40
    bool m_bPlays = false;                    // still has to
    bool m_bStops = false;
    bool m_bIsHeld = false; // it must not be heard any more, because something else comes in its place

    /**
     * @brief From where on it is heard, and when it has to be begun for that. 0x140A30BD0.
     * @return how long before EntryPosition
     */
    int32_t Prepare(int32_t EntryPosition, int32_t PlayPosition);

    /** @brief A fade that would begin before it does is made shorter. 0x140A2FC10. */
    void SetStop(int32_t Milliseconds, AkCurveInterpolation Curve, int32_t StopTime) noexcept;

    /** @brief 0x140A30D50. @param IsHeld nothing that is entered here may begin */
    void Process(int64_t Time, uint32_t FrameCount, bool IsHeld);
};

/** @brief A row of segments, each entered where the one before it is left. After Wwise's class of that name. */
class CAkChainCtx : public CAkMatrixAwareCtx
{
public:
    using ItemList = std::list<CAkScheduledItem>;

    CAkChainCtx(CAkMatrixSequencer& Sequencer, CAkMatrixAwareCtx* Parent, const CAkMusicNode* Node) noexcept
        : CAkMatrixAwareCtx(Sequencer, Parent), m_pNode(Node)
    {
    }

    CueResult Cue(const AkMusicTransitionRule* Rule, AkMusicSeek& Seek, int32_t& LookAhead, bool IsWrapped) override; // 0x140A345E0
    void Process(int64_t Time, uint32_t FrameCount, std::optional<int64_t> CutOff) override;                         // 0x140A348A0
    void FindNextWindow(CAkScheduleWindow& Window) override;                                                          // 0x140A342B0
    const CAkMusicNode* GetNode(void) const noexcept override { return m_pNode; }
    bool CanGoOn(void) const noexcept override; // 0x140A34090
    void EndTick(void) override;

    /** @brief Where in the row its own time begins. */
    int64_t GetEntryTime(void) const noexcept { return m_EntryTime; }

protected:
    /** @brief One segment more, or the end of the row. False when it has ended already. */
    virtual bool ScheduleMore(void) { return false; }

    /** @brief Starts anew with that piece of the playlist. */
    virtual bool JumpTo(uint32_t) { return false; }

    CAkScheduledItem& Append(int64_t Time, std::unique_ptr<CAkSegmentCtx> Segment);
    void VisitChildren(const std::function<void(CAkMusicCtx&)>& Visit) override;

    ItemList m_Items; // +0x88

private:
    /** @brief Some segments are always known ahead of the one at Time. 0x140A3FE40. */
    void UpdateChainLength(int64_t Time);

    const CAkMusicNode* m_pNode; // null for silence
    int64_t m_EntryTime = 0;     // +0x90
};

/** @brief Silence: what plays before a state chooses something. After Wwise's class of that name. */
class CAkNothingCtx final : public CAkChainCtx
{
public:
    CAkNothingCtx(CAkMatrixSequencer& Sequencer, CAkMatrixAwareCtx* Parent) : CAkChainCtx(Sequencer, Parent, nullptr)
    {
        Append(0, nullptr);
    }
};

/** @brief One segment that is not in a playlist. After Wwise's class of that name (0x140A3CD30). */
class CAkSequencableSegmentCtx final : public CAkChainCtx
{
public:
    CAkSequencableSegmentCtx(CAkMatrixSequencer& Sequencer, CAkMatrixAwareCtx* Parent, const CAkMusicSegment& Segment) noexcept
        : CAkChainCtx(Sequencer, Parent, &Segment), m_Segment(Segment)
    {
    }

    bool Init(void);

private:
    const CAkMusicSegment& m_Segment;
};

/**
 * @brief Goes through a playlist, which is a tree of groups, each played a number of times. After Wwise's class of that name (0x140A3D460
 * to 0x140A3F370). Groups that choose by chance, or one piece per round, are not built: the game has none.
 */
class AkRSIterator
{
public:
    explicit AkRSIterator(const std::vector<AkMusicRanSeqPlaylistItem>& Items);

    /** @brief To the first piece. 0x140A3DAC0. */
    void Start(void);

    /** @brief 0x140A3DD40. False when it is not in the playlist. */
    bool JumpTo(uint32_t PlaylistItemId);

    /** @brief 0x140A3DC20. */
    void JumpNext(void);

    /** @brief Null at the end. */
    const AkMusicRanSeqPlaylistItem* Get(void) const noexcept;

private:
    struct Level
    {
        size_t m_Item;
        size_t m_NextChild;
        uint32_t m_RoundsLeft; // 0: without end
    };

    /** @brief Writes down the children of the item at Index, and returns where the next one on its own level is. */
    size_t ReadChildren(size_t Index);
    void Push(size_t Item);
    bool FindPath(size_t Item, uint32_t PlaylistItemId, std::vector<size_t>& Path) const;

    /** @brief Down to a piece, or from group to group until there is one. */
    void Descend(void);

    const std::vector<AkMusicRanSeqPlaylistItem>& m_Items;
    std::vector<std::vector<size_t>> m_Children;
    std::vector<Level> m_Levels;
};

/** @brief A playlist. After Wwise's class of that name. */
class CAkSequenceCtx final : public CAkChainCtx
{
public:
    CAkSequenceCtx(CAkMatrixSequencer& Sequencer, CAkMatrixAwareCtx* Parent, const CAkMusicRanSeqCntr& Playlist)
        : CAkChainCtx(Sequencer, Parent, &Playlist), m_Playlist(Playlist), m_Iterator(Playlist.GetPlaylist())
    {
    }

    bool Init(void); // 0x140A3F7F0

protected:
    bool ScheduleMore(void) override;
    bool JumpTo(uint32_t PlaylistItemId) override; // 0x140A3FA30

private:
    /**
     * @brief The next piece, by the rule between it and the one before it. 0x140A3FBF0.
     * @return null when the playlist has ended already
     */
    const CAkScheduledItem* ScheduleNextSegment(void);

    /** @param SegmentId 0 for the end of the playlist. 0x140A3F4C0. */
    CAkScheduledItem& AppendItem(const AkMusicTransitionRule& Rule, CAkScheduledItem* Previous, uint32_t SegmentId);

    const CAkMusicRanSeqCntr& m_Playlist; // +0x98
    AkRSIterator m_Iterator;              // +0xA0
    bool m_bHasNext = true;               // +0xC8
};
