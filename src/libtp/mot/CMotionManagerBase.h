#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "libtp/mot/Cjf.h"
#include "libtp/mot/MotionChannel.h"
#include "libtp/mot/MotionPackages.h"

namespace tp::mot
{

/**
 * @brief Moves one model: its skeleton, the packages its motions come from, and up to eight channels of motions laid over each other. Class
 * name from RTTI, as the base of SnowBonePhyMotionMan (vtable 0x140AF4D90); it has one virtual function, the destructor. Constructor
 * 0x140844340 (read). Not built: the swinging bones (from +0x228 and +0x240 on), the feet that hold the model on the ground (+0x270), and
 * the sizes that the game gives to single bones (+0x380).
 */
class CMotionManagerBase
{
public:
    static constexpr int32_t kMaxChannels = 8;

    CMotionManagerBase(void) = default;
    virtual ~CMotionManagerBase(void) = default;

    CMotionManagerBase(const CMotionManagerBase&) = delete;
    CMotionManagerBase& operator=(const CMotionManagerBase&) = delete;

    /** @brief One more channel on top, or null if there are eight. 0x140844780 (read); retail's channels belong to the caller. */
    MotionChannel* AddChannel(int32_t PlayerCount, MotionChannel::Mode ChannelMode);

    /** @brief Forgets skeleton and motions. 0x140846630 (read). */
    void Reset(void) noexcept;

    /** @brief Begins anew with a skeleton, which has to stay where it is. 0x1408446C0 (read). */
    void SetSkeleton(const Cjf* Skeleton);
    const Cjf* GetSkeleton(void) const noexcept { return m_pSkeleton; }

    /**
     * @brief Adds the motions of a package, whose numbers go on from those of the ones before. False for a fifth package. 0x140844650
     * (read).
     */
    bool AddMotions(const res::Kpk& Package) { return m_Motions.Add(Package); }

    const MotionPackages& GetMotions(void) const noexcept { return m_Motions; }

    /** @brief 0x140846B20 (read). */
    bool Play(int32_t Channel, const MotionOrder& Order);

    /** @brief Plays a motion once the current one of the channel is at its end. The orders at +0x2B8, carried out in 0x140845D30 (read). */
    void PlayNext(int32_t Channel, const MotionOrder& Order) noexcept;

    MotionChannel* GetChannel(int32_t Channel) noexcept;

    /** @brief One step of time, and the place of the model in the world. 0x140845D30 and 0x140846910 (read). */
    void Update(float Seconds, const K_MATH::CMatrix& Root);

    /** @brief Whether the first track moves the root, too; without it the root stays at the model's place. +0x231. */
    void SetRootMoves(bool Moves) noexcept { m_bRootMoves = Moves; }

    /** @brief Whether sizes in the motions count. 0x140846D00 (read). */
    void SetAllowsScale(bool Allows) noexcept;

    /** @brief After the last step: every bone seen from its parent, the root from the world. 0x140845360 (read). */
    std::span<const K_MATH::CMatrix> GetLocalMatrices(void) const noexcept { return m_Local; }

    /** @brief After the last step: every bone in the world. 0x140845980 (read), 0x140845780 for a single one. */
    std::span<const K_MATH::CMatrix> GetMatrices(void);

    /** @brief What takes a vertex of the model at rest to its place in the world, for each bone. 0x140844810 (read). */
    std::vector<K_MATH::CMatrix> GetSkinMatrices(void);

    /**
     * @brief How far the motion of a channel takes the model during the last step, the way turned into the world. 0x140846240 (read), but
     * for the case that a foot is on the ground.
     */
    K_MATH::CMatrix GetRootStep(int32_t Channel) const noexcept;

private:
    struct Waiting
    {
        MotionOrder m_Order;
        bool m_bWaits = false;
    };

    void SetWithScale(bool WithScale) noexcept;
    void MakePose(void);
    void MakeLocalMatrices(void);
    void MakeMatrices(void);

    bool m_bWithScale = false;                              // +0x000: a motion with sizes plays
    K_MATH::CMatrix m_Root;                                 // +0x010
    std::vector<K_MATH::CMatrix> m_Local;                   // +0x090, one buffer for both in retail, with a state at +0x0A0
    std::vector<K_MATH::CMatrix> m_Matrices;                //
    bool m_bHasMatrices = false;                            //
    std::vector<std::unique_ptr<MotionChannel>> m_Channels; // +0x0A4
    MotionPackages m_Motions;                               // +0x0E8
    const Cjf* m_pSkeleton = nullptr;                       // +0x220
    bool m_bAllowsScale = true;                             // +0x230
    bool m_bRootMoves = false;                              // +0x231
    Waiting m_Next[kMaxChannels];                           // +0x2B8
    std::vector<BonePose> m_Pose;                           // on the stack in retail
    std::vector<BonePose> m_ChannelPose;                    // on the stack in retail
};

} // namespace tp::mot
