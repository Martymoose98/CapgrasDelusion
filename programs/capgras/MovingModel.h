#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "game/CModelMotionManager.h"
#include "game/MotionBinder.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/SceneMesh.h"
#include "libtp/mot/CMotionManagerBase.h"
#include "libtp/mot/CjfBinder.h"

/**
 * @brief A character out of its PACKs, moved by one of its motions. Ours, for the viewer: in the game an actor brings these together. Which
 * of the game's two motion managers moves it goes by its skeleton: a .cjf is libtp's, a .cjfs or the one in an .mdvl the older engine's.
 */
class MovingModel
{
public:
    /** @brief A PACK that needs the mesh and the motions, like "snow/chara/nier010". */
    void Load(const std::string& PackName) { m_Pack = tp::fwk::ResourceManager::GetInstance().Load(PackName.c_str()); }
    bool IsLoading(void) const { return m_Pack && m_Pack->IsLoading(); }

    /** @brief Once it is loaded. False when there is no mesh; without a motion it stands as it was made. */
    bool Create(tp::rhi::Device& Device);

    /** @brief Plays a motion by its number, or the next one that has more than one frame. False when there is none. */
    bool Play(int32_t Motion);
    bool PlayNext(void) { return Play(m_Motion + 1); }
    bool Play(const std::string& Name);

    /** @brief One step of time, with the feet at Place. */
    void Update(float Seconds, const tp::K_MATH::CMatrix& Place);

    const tp::gx::SceneMesh* GetMesh(void) const noexcept { return m_Mesh.get(); }
    void Finalize(void) { *this = MovingModel(); }

private:
    /** @brief What the PACK and all that it needs have in them. */
    struct Parts
    {
        const tp::res::ResourcePack* m_pMeshPack = nullptr;
        const tp::mot::Cjf* m_pSkeleton = nullptr;    // .cjf
        const tp::mot::Cjf* m_pOldSkeleton = nullptr; // .cjfs, or without one that of the .mdvl
        std::vector<tp::res::Kpk> m_Motions;          // .cmfl
        std::vector<tp::res::Kpk> m_OldMotions;       // .mdvl and .cmpl
    };

    void Collect(const tp::res::ResourcePack& Pack, Parts& Found);
    const tp::mot::MotionPackages& GetMotions(void) const noexcept;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
    tp::mot::Cjf m_MdvlSkeleton;
    std::unique_ptr<tp::mot::CMotionManagerBase> m_Manager; // one of these two
    std::unique_ptr<CModelMotionManager> m_OldManager;
    std::unique_ptr<tp::gx::IMotionBinder> m_Binder;
    std::unique_ptr<tp::gx::SceneMesh> m_Mesh;
    int32_t m_Motion = -1;
};
