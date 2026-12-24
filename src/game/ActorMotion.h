#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "game/CModelMotionManager.h"
#include "libtp/gx/IMotionBinder.h"
#include "libtp/mot/CMotionManagerBase.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief What moves an actor's model: libtp's motion manager for one with a .cjf skeleton, the older engine's for the others. Ours: retail
 * has the older one in every actor (+0x8B50), makes the other beside it (0x1403D05D0) and asks at every use which it is (0x1403D09B0).
 */
class ActorMotion
{
public:
    ActorMotion(void) = default;
    ActorMotion(const ActorMotion&) = delete;
    ActorMotion& operator=(const ActorMotion&) = delete;

    /** @brief Looks for skeleton and motions in the PACK and in all that it needs; the PACK has to stay. False without a skeleton. */
    bool Create(const tp::res::ResourcePack& Pack, int32_t ChannelCount, int32_t PlayersPerChannel);

    /**
     * @brief More motions, out of a PACK that has to stay: their numbers go on behind those that are there. 0x140151D40 (read), where they
     * take one of four places. False if there is none in it, or no place for them.
     */
    bool AddMotions(const tp::res::ResourcePack& Pack);
    bool AddMotions(const tp::res::Kpk& Package);

    /**
     * @brief Only the first PACKs' motions stay; who plays one of the others stops. True if the lowest channel did. Ours, for the end of a
     * scene of the story.
     */
    bool KeepFirstMotions(int32_t Packages) noexcept;

    bool IsCreated(void) const noexcept { return m_Manager || m_OldManager; }

    /** @brief Whether libtp's manager moves it. 0x1403D09B0 (read). */
    bool IsNew(void) const noexcept { return m_Manager != nullptr; }

    const tp::mot::MotionPackages& GetMotions(void) const noexcept;

    /**
     * @brief A motion by its name, whatever the case, or MotionPackages::kNoMotion. A name that begins with "_" is only the end of one:
     * what stands behind the model, from the first "_" on. 0x1403F8D70 (read).
     */
    int32_t Find(std::string_view Name) const;

    /** @brief Where the last sample of a motion has the model. 0x140154E50 with -1 for the frame (read). */
    tp::K_MATH::CMatrix GetEndMatrix(int32_t Motion) const noexcept;

    const tp::mot::MotionChannel* GetChannel(int32_t Channel) const noexcept;
    tp::mot::MotionChannel* GetChannel(int32_t Channel) noexcept;
    bool Play(int32_t Channel, const tp::mot::MotionOrder& Order);

    /**
     * @brief From now on sizes in the motions count, which the older engine leaves out if nobody asks for them: birds hide their folded wings
     * like that in the air. libtp's manager looks for itself. 0x140403330 (read).
     */
    void UseSizes(void) noexcept;

    /** @brief Whether a channel moves what hangs on a bone; it always moves the bone itself. 0x14015A1F0 with 0x1404034E0 (read). */
    void SetBelowBoneMoved(int32_t Channel, const char* BoneName, bool Moves) noexcept;

    /** @brief Nothing lies over the lowest channel any more. 0x14015A3D0 (read). */
    void StopUpperChannels(void) noexcept;

    /** @brief One step of time at a place in the world. */
    void Update(float Seconds, const tp::K_MATH::CMatrix& Place);

    /** @brief The model somewhere else, as it is. Ours: retail writes the place into the manager. */
    void MoveTo(const tp::K_MATH::CMatrix& Place);

    /** @brief Null until there is one. */
    const tp::mot::Cjf* GetSkeleton(void) const noexcept;

    /** @brief A bone of the skeleton in the world, as the pose has it now. */
    tp::K_MATH::CMatrix GetBoneMatrix(int32_t Bone) const noexcept;

    /** @brief The matrix of a bone in its parent, to be changed; null for a bone that there is not. */
    tp::K_MATH::CMatrix* ChangeLocalMatrix(int32_t Bone) noexcept;

    /** @brief The one of the two managers that moves the model; the other one is null. */
    tp::mot::CMotionManagerBase* GetManager(void) const noexcept { return m_Manager.get(); }
    CModelMotionManager* GetOldManager(void) const noexcept { return m_OldManager.get(); }

    /** @brief How far the motion of a channel went in the last step, turned into the world. */
    tp::K_MATH::CMatrix GetRootStep(int32_t Channel) const noexcept;

    /** @brief The matrices for the collision and the skin, for each bone. */
    std::vector<tp::K_MATH::CMatrix> GetSkinMatrices(void);

    /** @brief What brings the pose to a mesh; null until there is a skeleton. */
    tp::gx::IMotionBinder* GetBinder(void) const noexcept { return m_Binder.get(); }

private:
    struct Parts;

    void Collect(const tp::res::ResourcePack& Pack, Parts& Found);

    tp::mot::Cjf m_ModelSkeleton; // out of an .mdvl
    std::unique_ptr<tp::mot::CMotionManagerBase> m_Manager;
    std::unique_ptr<CModelMotionManager> m_OldManager;
    std::unique_ptr<tp::gx::IMotionBinder> m_Binder;
};
