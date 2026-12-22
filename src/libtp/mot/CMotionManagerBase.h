#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "libtp/mot/CPhysicalBoneCollision.h"
#include "libtp/mot/Cjf.h"
#include "libtp/mot/MotionChannel.h"
#include "libtp/mot/MotionPackages.h"
#include "libtp/mot/PhysicsBoneSet.h"

namespace tp::mot
{

/**
 * @brief Moves one model: its skeleton, the packages its motions come from, and up to eight channels of motions laid over each other. Class
 * name from RTTI, as the base of SnowBonePhyMotionMan (vtable 0x140AF4D90); it has one virtual function, the destructor. Constructor
 * 0x140844340 (read). Not built: the sizes that the game gives to single bones (+0x380). Left out: the feet that hold the model on the
 * ground (+0x270), as nothing in the game ever names one.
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

    /** @brief Nobody may play one of the others any more. */
    void KeepFirstMotions(int32_t Packages) noexcept { m_Motions.KeepFirst(Packages); }

    const MotionPackages& GetMotions(void) const noexcept { return m_Motions; }

    /** @brief 0x140846B20 (read). */
    bool Play(int32_t Channel, const MotionOrder& Order);

    /** @brief Plays a motion once the current one of the channel is at its end. The orders at +0x2B8, carried out in 0x140845D30 (read). */
    void PlayNext(int32_t Channel, const MotionOrder& Order) noexcept;

    MotionChannel* GetChannel(int32_t Channel) noexcept;

    /** @brief One step of time, and the model's place in the world. The swinging bones go with it. 0x140845D30 and 0x140846910 (read). */
    void Update(float Seconds, const K_MATH::CMatrix& Root);

    /** @brief The place of the model as the last Update had it. 0x140846470 (read). */
    const K_MATH::CMatrix& GetRoot(void) const noexcept { return m_Root; }

    /** @brief The bones of the skeleton that swing, and what keeps them out. 0x1408447C0, 0x1408447A0 and 0x140846C70 (read). */
    void SetPhysicsBones(std::span<const PbsBone> Bones, const tpMotPhyBoneCollision* Collision);
    PhysicsBoneSet& GetPhysicsBones(void) noexcept { return m_PhysicsBones; }

    /** @brief Whether the bones swing. +0x232. */
    void SetPhysicsEnabled(bool Enabled) noexcept { m_bPhysicsEnabled = Enabled; }
    bool HasPhysics(void) const noexcept { return m_bPhysicsEnabled && m_PhysicsBones.GetCount() > 0; }

    /** @brief The pose of the motions once more, without the swinging bones; for steps without time in between. 0x140845360 (read). */
    void RestorePose(void);

    /** @brief One step of the swinging bones alone. 0x140846010 (read). */
    void UpdatePhysics(float Seconds);

    /** @brief They hang still where the pose has them, and it follows them. 0x1408468D0 (read). */
    void ResetAndUpdatePhysics(void);

    /** @brief Whether the first track moves the root, too; without it the root stays at the model's place. +0x231. */
    void SetRootMoves(bool Moves) noexcept { m_bRootMoves = Moves; }

    /** @brief Whether sizes in the motions count. 0x140846D00 (read). */
    void SetAllowsScale(bool Allows) noexcept;

    /** @brief After the last step: every bone seen from its parent, the root from the world. 0x140845360 (read). */
    std::span<const K_MATH::CMatrix> GetLocalMatrices(void) const noexcept { return m_Local; }

    /** @brief A pose that somebody else has made, for the bones that both have. Ours: retail's binder writes into the buffer itself. */
    void SetLocalMatrices(std::span<const K_MATH::CMatrix> Matrices, const K_MATH::CMatrix& Root);

    /** @brief A bone's matrix, to be changed. All that hangs on it follows. */
    K_MATH::CMatrix& ChangeLocalMatrix(int32_t Bone) noexcept;

    /** @brief After the last step: every bone in the world. 0x140845980 (read). */
    std::span<const K_MATH::CMatrix> GetMatrices(void);

    /** @brief One bone in the world, worked out from the bones above it. 0x140845780 (read). */
    K_MATH::CMatrix GetBoneMatrix(int32_t Bone) const noexcept;

    /** @brief What takes a vertex of the model at rest to its place in the world, for each bone. 0x140844810 (read). */
    std::vector<K_MATH::CMatrix> GetSkinMatrices(void);

    /**
     * @brief How far the motion of a channel takes the model during the last step, the way turned into the world. 0x140846240 (read), but
     * for the case that a foot is on the ground, which never comes about (docs/formats/swinging_bones.md).
     */
    K_MATH::CMatrix GetRootStep(int32_t Channel) const noexcept;

private:
    struct Waiting
    {
        MotionOrder m_Order;
        bool m_bWaits = false;
    };

    /** @brief A bone in the world, and without the sizes that its children do not take over. */
    struct WorldBone
    {
        K_MATH::CMatrix m_Matrix;
        K_MATH::CMatrix m_Turn;
    };

    void SetWithScale(bool WithScale) noexcept;
    WorldBone MakeWorldBone(int32_t Bone, const WorldBone* Parent, const K_MATH::CVector& RootScale) const noexcept;
    void MakePose(void);
    void MakeLocalMatrices(void);
    void MakeMatrices(void);

    bool m_bWithScale = false;                                // +0x000: a motion with sizes plays
    K_MATH::CMatrix m_Root;                                   // +0x010
    std::vector<K_MATH::CMatrix> m_Local;                     // +0x090, one buffer for both in retail, with a state at +0x0A0
    std::vector<K_MATH::CMatrix> m_Matrices;                  //
    bool m_bHasMatrices = false;                              //
    std::vector<std::unique_ptr<MotionChannel>> m_Channels;   // +0x0A4
    MotionPackages m_Motions;                                 // +0x0E8
    const Cjf* m_pSkeleton = nullptr;                         // +0x220
    bool m_bAllowsScale = true;                               // +0x230
    bool m_bRootMoves = false;                                // +0x231
    bool m_bPhysicsEnabled = true;                            // +0x232, together with +0x233, which nothing sets otherwise
    PhysicsBoneSet m_PhysicsBones;                            // +0x240
    std::optional<CPhysicalBoneCollision> m_PhysicsCollision; // +0x260
    Waiting m_Next[kMaxChannels];                             // +0x2B8
    std::vector<BonePose> m_Pose;                             // on the stack in retail
    std::vector<BonePose> m_ChannelPose;                      // on the stack in retail
};

} // namespace tp::mot
