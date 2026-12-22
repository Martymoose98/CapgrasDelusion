#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "libtp/mot/MotionChannel.h"
#include "libtp/mot/MotionPackages.h"

/**
 * @brief Moves a model of the older engine, a .mdvl, with the motions in it and in .cmpl files. The game has it beside
 * tp::mot::CMotionManagerBase, which was made after it and differs in small things only: here a bone's size makes its children larger, a
 * channel goes by the bones of its current motion, and sizes count only when asked for. Retail has no name for the class; read from
 * 0x1403FE130 to 0x140403230.
 */
class CModelMotionManager
{
public:
    static constexpr int32_t kMaxChannels = 8;

    /** @brief One more channel on top, or null if there are eight. */
    tp::mot::MotionChannel* AddChannel(int32_t PlayerCount, tp::mot::MotionChannel::Mode ChannelMode);
    tp::mot::MotionChannel* GetChannel(int32_t Channel) noexcept;

    /** @brief Begins anew with a skeleton, which has to stay where it is. 0x1403FE130 and 0x140401C00 (read). */
    void SetSkeleton(const tp::mot::Cjf* Skeleton);
    const tp::mot::Cjf* GetSkeleton(void) const noexcept { return m_pSkeleton; }

    /** @brief Retail joins a model's own motions and those of its .cmpl files into one package before, in 0x1403F9950 (read). */
    bool AddMotions(const tp::res::Kpk& Package) { return m_Motions.Add(Package); }

    /** @brief Nobody may play one of the others any more. */
    void KeepFirstMotions(int32_t Packages) noexcept { m_Motions.KeepFirst(Packages); }

    /** @brief 0x140401880 (read) finds a motion by its name. */
    const tp::mot::MotionPackages& GetMotions(void) const noexcept { return m_Motions; }

    /** @brief 0x140403230 and 0x140402D90 (read). */
    bool Play(int32_t Channel, const tp::mot::MotionOrder& Order);

    /** @brief One step of time, and the place of the model in the world. 0x140401100 (read). */
    void Update(float Seconds, const tp::K_MATH::CMatrix& Root);

    /** @brief The model somewhere else, and nothing in it moves: neither its motion nor what swings on it. Ours. */
    void MoveTo(const tp::K_MATH::CMatrix& Root);

    /** @brief Whether sizes in the motions count. +0xD0. */
    void SetWithScale(bool WithScale) noexcept;

    /** @brief Whether the first track moves the root, too. +0xD1. */
    void SetRootMoves(bool Moves) noexcept { m_bRootMoves = Moves; }

    /** @brief After the last step: every bone seen from its parent, the root from the world. 0x140400570 (read). */
    std::span<const tp::K_MATH::CMatrix> GetLocalMatrices(void) const noexcept { return m_Local; }

    /** @brief A bone's matrix, to be changed. All that hangs on it follows. */
    tp::K_MATH::CMatrix& ChangeLocalMatrix(int32_t Bone) noexcept;

    /** @brief The pose of the motions once more, without what swings; for steps without time in between. 0x140400570 (read). */
    void RestorePose(void);

    /** @brief One bone in the world, worked out from the bones above it. 0x140400A00 (read). */
    tp::K_MATH::CMatrix GetBoneMatrix(int32_t Bone) const noexcept;

    /** @brief After the last step: every bone in the world. 0x140400B60 and 0x140401F40 (read). */
    std::span<const tp::K_MATH::CMatrix> GetMatrices(void);

    /** @brief What takes a vertex of the model at rest to its place in the world, for each bone. 0x1403FE5D0 (read). */
    std::vector<tp::K_MATH::CMatrix> GetSkinMatrices(void);

    /**
     * @brief How far the motion of a channel takes the model during the last step, the way turned into the world. 0x140401530 (read), but
     * for the case that a foot is on the ground, which never comes about (docs/formats/swinging_bones.md).
     */
    tp::K_MATH::CMatrix GetRootStep(int32_t Channel) const noexcept;

private:
    void MakePose(void);
    void MakeLocalMatrices(void);
    void PlaceRoot(void);
    bool IsMoved(void) const noexcept;

    tp::K_MATH::CMatrix m_Root;                                      // +0x00
    std::vector<tp::K_MATH::CMatrix> m_Local;                        // +0x40, one buffer for both in retail, with a state at +0x58
    std::vector<tp::K_MATH::CMatrix> m_Matrices;                     //
    bool m_bHasMatrices = false;                                     //
    std::vector<std::unique_ptr<tp::mot::MotionChannel>> m_Channels; // +0x5C
    tp::mot::MotionPackages m_Motions;                               // +0xB8
    const tp::mot::Cjf* m_pSkeleton = nullptr;                       // +0xC0
    bool m_bWithScale = false;                                       // +0xD0
    bool m_bRootMoves = false;                                       // +0xD1
    std::vector<tp::mot::BonePose> m_Pose;                           // on the stack in retail
    std::vector<tp::mot::BonePose> m_ChannelPose;                    // on the stack in retail
};
