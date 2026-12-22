#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "game/ActorMotion.h"
#include "game/CPhysicalChainModelBase.h"
#include "game/LerpParameter.h"
#include "game/PhysicsBoneParam.h"
#include "game/SnowBonePhysicsBinder.h"
#include "libtp/math/KMath.h"
#include "libtp/mot/Pbc.h"
#include "libtp/mot/Pbs.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResourcePack.h"

/** @brief The files of a model that have to do with what swings. They have to stay. The name is ours. */
struct PhysicsFiles
{
    std::span<const tp::mot::PbsBone> m_Bones;                    // .pbs
    const tp::mot::tpMotPhyBoneCollision* m_pCollision = nullptr; // .pbc
    tp::res::Kpk m_OldModel;                                      // .mdvl

    /** @brief Out of a PACK and all that it needs. */
    static PhysicsFiles Find(const tp::res::ResourcePack& Pack);
};

/**
 * @brief What swings on an actor's model, and when it is held still: libtp's bones on a model that libtp moves, the same on one of the
 * older engine, or that engine's own chains. Ours as a class: in retail CActorModelBase has it all itself (+0x8C98 to +0x8CAB, +0x8F12 to
 * +0x8F20 and +0x14340) in its vtable's functions 150 to 152, 158, 256, 257 and 259.
 */
class ActorPhysics
{
public:
    ActorPhysics(void) = default;
    ActorPhysics(const ActorPhysics&) = delete;
    ActorPhysics& operator=(const ActorPhysics&) = delete;

    /**
     * @brief Makes all that swings on a model that one of the two managers moves; the other one is null. The model's name and the table of
     * other values, or null, are for 0x1401564B0 and 0x140158A10; before them the end of 0x140155BE0 (read).
     */
    void Create(const PhysicsFiles& Files, tp::mot::CMotionManagerBase* pManager, CModelMotionManager* pOldManager,
                const std::string& Model, const snow::physics_bone_param_package* pValues);

    /** @brief The same for the model of a PACK, with the game's table. */
    void Create(const tp::res::ResourcePack& Pack, const ActorMotion& Motion);
    void Clear(void) noexcept;

    bool HasBones(void) const noexcept;

    // What an actor or a script may ask for; it is done in the next frame.

    /** @brief Hung up anew where the motion has them, and with BeforeSeen come to rest before anybody sees them. +0x8CA8 and +0x8CA9. */
    void RequestReset(bool BeforeSeen) noexcept
    {
        m_bResets = true;
        m_bComesToRest = m_bComesToRest || BeforeSeen;
    }

    /** @brief Put at once to where they rest; only for models that libtp moves. +0x8CAA. */
    void RequestRest(void) noexcept { m_bRests = true; }

    /** @brief In the next frame the model is somewhere else, and they go along as they are. +0x8CAB. */
    void MoveAlong(void) noexcept { m_bMovesAlong = true; }

    /** @brief The older chains stand still for some frames. +0x8F14. */
    void HoldStill(int32_t Frames) noexcept { m_HoldFrames = Frames; }

    /**
     * @brief How much of the motion a joint keeps from now on, 0 to 1, after some seconds. Of models that libtp moves; retail does the same
     * to the older chains. +0x8F28: 0x1406D09F0 (read).
     */
    void SetMotionShare(int32_t Joint, float Share, float Seconds) noexcept;

    /** @brief The joint swings freely again. 0x140621A60 (read). */
    void EndMotionShare(int32_t Joint) noexcept;

    /** @brief Whether they swing at all. +0x8F12. */
    void SetEnabled(bool Enabled) noexcept { m_bIsEnabled = Enabled; }
    bool IsEnabled(void) const noexcept { return m_bIsEnabled; }

    /**
     * @brief After the older engine has moved the model: 0x140157350 and 0x140157A50 (read). Place is the actor's, LastWay how far it went
     * in the frame before.
     */
    void UpdateOld(float Seconds, const tp::K_MATH::CMatrix& Place, const tp::K_MATH::CVector& LastWay);

    /** @brief After the pose of a model that libtp moves has been brought to its place: 0x14015A4A0 and 0x140158270 (read). */
    void UpdateNew(float Seconds, const tp::K_MATH::CVector& Position);

    /** @brief At the end of a frame: 0x1406212D0 and 0x140621C00 (read), but for what single motions say (0x1401594A0). */
    void UpdateShares(float Seconds) noexcept;

private:
    /** @brief The model's shape with the same number, or what the table has in its place. */
    struct ChainShape
    {
        ChainShapeRecord::Kind m_Kind;
        int32_t m_Joint;
        int32_t m_OtherJoint;
        tp::K_MATH::CVector m_Offset;
        std::array<float, 3> m_Size;
    };

    struct Chain
    {
        std::unique_ptr<CPhysicalChainModelBase> m_Chain;
        std::array<int32_t, kShapesPerChain> m_Shapes;
    };

    void CreateChains(const tp::res::Kpk& Model);
    void ApplyBoneValues(const snow::physics_bone_param_package::BoneModel& Values, const tp::mot::Cjf& Skeleton) noexcept;
    void ApplyChainValues(const snow::physics_bone_param_package::ChainModel& Values, const tp::mot::Cjf& Skeleton);

    /** @brief One of a CActorModelBase::multi_rate. 200 bytes in retail, set up by 0x140621200 (read). */
    struct JointShare
    {
        int32_t m_Joint;
        lerp_parameter<float> m_Value = { 0.0f, 0.1f, 0.001f, 0.001f };
    };

    JointShare* FindShare(int32_t Joint) noexcept;

    tp::mot::PhysicsBoneSet* GetBones(void) const noexcept;
    void UpdateBinder(float Seconds, const tp::K_MATH::CMatrix& Place);
    void UpdateChains(float Seconds, const tp::K_MATH::CVector& Position);
    void ComeToRest(const tp::K_MATH::CVector& Position);

    tp::mot::CMotionManagerBase* m_pManager = nullptr;
    CModelMotionManager* m_pOldManager = nullptr;
    std::unique_ptr<SnowBonePhysicsBinder> m_Binder;            // +0x14340
    std::vector<Chain> m_Chains;                                // +0x8CA0
    std::array<ChainShape, kMaxChainShapes> m_ChainShapes = {}; // made in every step in retail
    std::array<bool, kMaxChainShapes> m_HasChainShape = {};

    std::vector<JointShare> m_Shares; // +0x8F28, one for each bone that swings

    bool m_bIsEnabled = true;    // +0x8F12
    bool m_bResets = false;      // +0x8CA8
    bool m_bComesToRest = false; // +0x8CA9
    bool m_bRests = false;       // +0x8CAA
    bool m_bMovesAlong = false;  // +0x8CAB
    int32_t m_HoldFrames = 0;    // +0x8F14
};
