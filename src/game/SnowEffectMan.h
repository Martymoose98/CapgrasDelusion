#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/ResLevel.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/effect_lib/EffectTextures.h"
#include "libtp/eft/ResEfd.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/rs/System.h"

/**
 * @brief The effects of the map: those of the level's records, all with the files of one PACK. A singleton in retail too; the player's, the
 * enemies' and the scripts' own effects also go through it, which is not built. tp::eft::EffectManWrapper, which stands between it and the
 * effects there, gives them a thread of their own and is left out.
 */
class SnowEffectMan
{
public:
    static constexpr uint32_t kGroupCount = 8;

    static SnowEffectMan& GetInstance(void);

    /** @brief Asks for effect/<LEVEL>; some levels have none. In 0x14070F8A0 with 0x140359230 (read). */
    void Load(const char* Level);

    bool IsLoading(void) const noexcept { return m_Pack && m_Pack->IsLoading(); }

    /** @brief Keeps a record of the level, which has to stay. 0x140356C30 (read): more than a group can hold are left out. */
    void AddLevelEffect(const LevelEffect& Record);

    /** @brief Starts everything that belongs to no group, when the map begins. 0x140356CA0 (read). */
    void StartUngrouped(void) { Start(m_Items[kUngrouped]); }

    /** @brief Starts what is not started yet of a group; the scripts do that. 0x140357CF0 (read). */
    void StartGroup(uint32_t Group);

    /** @brief A group's effects bear nothing more and fade; it can be started again at once. 0x140359720 and 0x1408374B0 (read). */
    void StopGroup(uint32_t Group);

    /**
     * @brief Starts an effect of the PACK by its name, once the PACK is there. The end of 0x1403573E0 (read), which first looks the name up
     * by a number of the tables in param/effect/effect_number_table.
     * @return names nothing while the PACK is still on its way, or if it has no such effect.
     */
    tp::effect_lib::CEffectHandle Create(const char* EffectName, const tp::K_MATH::CMatrix& Place);

    bool IsPlaying(tp::effect_lib::CEffectHandle Effect) const noexcept { return m_Effects.Find(Effect) != nullptr; }

    /** @brief The PACK of a mesh that particles show, or null. It is one of those that the effects' PACK needs. */
    const tp::res::ResourcePack* FindMeshPack(const std::string& MeshName) const;

    /** @brief A frame of all effects. */
    void Update(float DeltaSeconds) { m_Effects.Update(DeltaSeconds); }

    /** @brief Fills the lists for a picture, with what the stage says about colour and distance (0x1403F70E0 and 0x140073A80, read). */
    void Draw(const tp::rs::SceneCamera& Camera, float Aspect);

    /** @brief Puts the lamps of the last Draw behind those that are in Lights already. They stay until the next call. */
    void AddLamps(tp::rs::SceneLights& Lights);

    const tp::effect_lib::EffectDrawLists& GetDrawLists(void) const noexcept { return m_DrawLists; }
    const tp::effect_lib::EffectTextures& GetTextures(void) const noexcept { return m_Textures; }
    const tp::effect_lib::CEffectMan& GetEffects(void) const noexcept { return m_Effects; }

    /** @brief Ends all effects and lets go of the PACK. 0x140358180 and 0x140359260 (read). */
    void Clear(void);

private:
    static constexpr uint32_t kMaxItems = 512; // of a group
    static constexpr uint32_t kUngrouped = kGroupCount;

    struct Item
    {
        const LevelEffect* m_pRecord = nullptr;
        tp::effect_lib::CEffectHandle m_Effect; // +0x08
        bool m_bIsStarted = false;              // +0x0C
    };

    SnowEffectMan(void) = default;

    /** @brief Finds the file and its list in the PACK, once it is there. */
    bool OpenFile(void);
    void Start(std::vector<Item>& Items);

    /** @brief The number of the effect that a row of the PACK's list names, -1 for none. 0x1407E1590 (read) looks them all up at once. */
    int32_t FindEffect(uint32_t Row) const;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
    std::string m_FileName;
    const tp::eft::ResEfd* m_pFile = nullptr; // in m_Pack
    std::array<std::vector<Item>, kGroupCount + 1> m_Items; // +0x108, and one more for those without a group
    tp::effect_lib::CEffectMan m_Effects;
    tp::effect_lib::EffectTextures m_Textures;
    tp::effect_lib::EffectDrawLists m_DrawLists;
    std::vector<tp::rs::GroupLight> m_Lamps;
};
