#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

class CActor;

/** @brief A row of actor_movement_param.bxon: what the actor manager may spend on a map. The name follows the file's own type. */
struct ActorStageMoveParam
{
    tp::fnd::RelPtr<char> m_Map;
    int32_t m_MostInCell; // of the grid of 128 x 128; whoever would be one too many is told, and no class listens
    int32_t m_MostMoves;  // in a frame
    int32_t m_MostAtOnce; // ActorCrowd: so many of the next ones may be pushed by one,
    int32_t m_MostSteps;  // and so many steps may be taken for all
    int32_t m_Unknown14;
    int32_t m_Neighbours;  // so far up and down the list an actor looks for others
    int32_t m_SortedCount; // so many of the nearest are in order
    float m_Unknown20[6];
};

static_assert(sizeof(ActorStageMoveParam) == 56);

/** @brief What the file holds. Its type name says ActorStageMoveParamPackage. */
struct ActorStageMoveParamPackage
{
    static constexpr uint32_t kTypeId = 0x8CFF16D0;

    uint32_t m_RowCount;
    tp::fnd::RelPtr<ActorStageMoveParam> m_Rows;
};

/**
 * @brief How people and enemies go their way: one after the other, those nearest to the player first, and none of them through the player
 * or through another one. Who is in the way is not pushed: who moves gives way itself, or stops. The player's own way is ActorCrowd's.
 * In retail these are functions of the actor manager and its list at +0x66090; the class is ours.
 */
class ActorMovement
{
public:
    void LoadFiles(void);
    bool AreFilesLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }
    void Finalize(void) noexcept;

    /** @brief The numbers of a map, or those of the row that is called "default". 0x14014CD70 (read). */
    void BeginMap(std::string_view Map);
    void TakeRow(const ActorStageMoveParam& Row) noexcept;

    /** @brief Those who move in this frame, in the order in which they do. 0x14014BD90 and 0x1401482B0 (read), and see Sort. */
    void Begin(std::vector<CActor*> Actors, const tp::K_MATH::CVector& PlayerPlace);

    /** @brief Null for one that has been removed since. */
    const std::vector<CActor*>& GetActors(void) const noexcept { return m_Actors; }
    void Forget(const CActor& Actor) noexcept;
    void Clear(void) noexcept { m_Actors.clear(); }

    /**
     * @brief One of them goes its way, round the others and against the level. 0x14014DAC0 and the lines before it in 0x14014D890 (read).
     * Not built: slot 21, which holds nobody back that is built, and slot 76 (+0x1414), with which the level is asked without a way, too.
     */
    void Move(size_t Index, float Seconds, uint32_t Frame);

private:
    /** @brief One of the list hears of those near it. 0x140148C50 (read), which retail asks as a step of its own. */
    void TellWhoIsNear(size_t Index) const;

    /**
     * @brief The first one whose sphere is in the one that Move is about, once it has gone its way: the player, wherever that is, then the
     * neighbours in the list. 0x14014B7A0 (read). Not built: the one that slot 79 names (+0x1EC), who comes before the neighbours.
     */
    CActor* FindInWay(size_t Index, float Radius, size_t Neighbours, bool OnlyAhead) const;

    /** @brief False if it stays where it is. */
    bool GiveWay(size_t Index);

    void Sort(const tp::K_MATH::CVector& PlayerPlace);

    // What retail's constructor sets (0x1401486C0), which is the file's row "default", too.
    size_t m_MostMoves = 80;   // +0x67BCC
    size_t m_Neighbours = 12;  // +0x67BDC
    size_t m_SortedCount = 16; // +0x67BE0

    std::vector<CActor*> m_Actors; // +0x66090
    size_t m_MoveCount = 0;        // +0x67BA0
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
};
