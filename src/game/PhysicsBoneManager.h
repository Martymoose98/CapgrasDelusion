#pragma once

#include <string>

#include "game/PhysicsBoneParam.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{

/**
 * @brief Keeps the table of values that take the place of those in the models' own files. Class name and singleton from RTTI
 * (0x140156A70, read). Retail also keeps what it has worked out for each model; ours has that in the actor.
 */
class app_physics_bone_manager
{
public:
    static app_physics_bone_manager& GetInstance(void);

    /** @brief Asks for the file; it stays for good. */
    void LoadFiles(void);
    bool IsLoading(void) const { return m_Files && m_Files->IsLoading(); }
    void Finalize(void) noexcept { m_Files = {}; }

    /** @brief The table, or null as long as the file is not there. */
    const physics_bone_param_package* GetValues(void) const noexcept;

    /**
     * @brief The name of a newer model for one of the eight Niers that the older engine moves, else the same name. 0x1403B05C0 (read); in
     * small letters, as both callers want it.
     */
    static std::string GetNewName(const std::string& Model);

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
};

} // namespace snow
