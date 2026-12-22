#pragma once

#include <memory>

#include "libtp/fwk/Scene.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief The first scene: loads what everything else needs, then lets the application go on. Class name and functions from RTTI
 * (vtable 0x140AC1918).
 */
class SceneBoot final : public tp::fwk::SceneTask
{
public:
    static std::unique_ptr<tp::fwk::SceneTask> Create(void) { return std::make_unique<SceneBoot>(); }

    /** @brief 0x14007D630 (read). */
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;

protected:
    /** @brief 0x14007D4B0 (read). */
    bool OnSceneInitialize(void) override;

private:
    void RegisterEnums(void);

    bool m_bIsDone = false;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Resident;     // +0xE8
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Common;       // +0xF0
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_DebugCommon;  // +0xF8, a developer's pack that does not ship
};
