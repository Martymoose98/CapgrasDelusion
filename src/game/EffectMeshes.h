#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/gx/SceneMesh.h"

class SnowEffectMan;

/**
 * @brief The particles that are meshes, as the renderer takes them: one mesh object for each that is there at the same time. Ours: in
 * retail CEffectModelParts makes the nodes of the scene itself.
 */
class EffectMeshes
{
public:
    /**
     * @brief Puts the meshes of the last SnowEffectMan::Draw in their places and adds them to Seen. They stay until the next Update.
     * @param Seconds the scene's time, by which materials move.
     */
    void Update(const SnowEffectMan& Effects, float Seconds, std::vector<tp::gx::SceneMesh*>& Seen);

    /** @brief With the render system idle, and before the PACK of the effects goes. */
    void Clear(void) { m_Meshes.clear(); }

private:
    /** @brief A mesh keeps to its particle, because the renderer remembers where it was in the last picture. */
    struct Entry
    {
        std::unique_ptr<tp::gx::SceneMesh> m_Mesh; // null for one that cannot be drawn
        const void* m_pOwner = nullptr;
        bool m_bIsUsed = false; // in this picture
    };

    /** @brief The entry of a particle, else a free one, else a new one. */
    Entry& FindEntry(const SnowEffectMan& Effects, const tp::effect_lib::EffectModel& Model);

    std::map<std::string, std::vector<Entry>> m_Meshes; // by their names
};
