#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/EffectNumbers.h"
#include "game/EffectOtherNames.h"
#include "game/ResLevel.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/effect_lib/EffectTextures.h"
#include "libtp/eft/ResEfd.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/rs/System.h"

/**
 * @brief All effects of the game: those of the level's records, and by CreateByNumber those of the player, the enemies and the scripts. A
 * singleton in retail too. tp::eft::EffectManWrapper, which stands between it and the effects there, gives them a thread of their own and
 * is left out.
 */
class SnowEffectMan
{
public:
    static constexpr uint32_t kGroupCount = 8;

    static SnowEffectMan& GetInstance(void);

    /** @brief Asks for effect/<LEVEL>; some levels have none. In 0x14070F8A0 with 0x140359230 (read). */
    void Load(const char* Level);

    /**
     * @brief Asks for one more PACK of effects, until the map ends: "Book" for effect/Book. What the script command _LoadEffectData does
     * (0x1406E2AF0). One that is there already is not loaded again.
     */
    void LoadPack(const char* Name);

    /** @brief Asks for effect/effect_com, which has most effects of characters, and for the numbers. They stay until the program ends. */
    void LoadCommon(void);

    bool IsLoading(void) const noexcept;

    /** @brief Keeps a record of the level, which has to stay. 0x140356C30 (read): more than a group can hold are left out. */
    void AddLevelEffect(const LevelEffect& Record);

    /** @brief Starts everything that belongs to no group, when the map begins. 0x140356CA0 (read). */
    void StartUngrouped(void) { Start(m_Items[kUngrouped]); }

    /** @brief Starts what is not started yet of a group; the scripts do that. 0x140357CF0 (read). */
    void StartGroup(uint32_t Group);

    /** @brief A group's effects bear nothing more and fade; it can be started again at once. 0x140359720 and 0x1408374B0 (read). */
    void StopGroup(uint32_t Group);

    /**
     * @brief Starts an effect by its name, from the PACK that came last of those that have it. The player's actions do that: their effects
     * are in the common PACK (LoadCommon), and most have no number.
     * @return names nothing while the PACK is still on its way, or if there is no such effect.
     */
    tp::effect_lib::CEffectHandle Create(const char* EffectName, const tp::K_MATH::CMatrix& Place);

    /**
     * @brief The way for enemies, events and scripts to start an effect: by the number that retail's code and scripts give, 0x1403573E0
     * (read). Its PACK has to be there: LoadCommon has those of effect_num_table.bxon, LoadPack the others'.
     * @return for Find and Stop; names nothing if the number or its PACK is not there.
     */
    tp::effect_lib::CEffectHandle CreateByNumber(uint32_t Number, const tp::K_MATH::CMatrix& Place);

    /** @brief Which effects stand in for others at the moment. */
    EffectOtherNames& GetOtherNames(void) noexcept { return m_OtherNames; }

    /** @brief To move an effect, or to change its size, colour and speed. Null once it is gone, so ask again in every frame. */
    tp::effect_lib::CEffect* Find(tp::effect_lib::CEffectHandle Effect) const noexcept { return m_Effects.Find(Effect); }

    /** @brief Ends an effect. @param bNow at once; else it bears no more, and what is there fades. */
    void Stop(tp::effect_lib::CEffectHandle Effect, bool bNow) noexcept;

    bool IsPlaying(tp::effect_lib::CEffectHandle Effect) const noexcept { return m_Effects.Find(Effect) != nullptr; }

    /** @brief The PACK of a mesh that particles show, or null. It is one of those that the PACK of the effect's file needs. */
    const tp::res::ResourcePack* FindMeshPack(const tp::eft::ResEfd* pFile, const std::string& MeshName) const;

    /** @brief A frame of all effects, after a look at what was loaded. */
    void Update(float DeltaSeconds);

    /** @brief Fills the lists for a picture, with what the stage says about colour and distance (0x1403F70E0 and 0x140073A80, read). */
    void Draw(const tp::rs::SceneCamera& Camera, float Aspect);

    /** @brief Puts the lamps of the last Draw behind those that are in Lights already. They stay until the next call. */
    void AddLamps(tp::rs::SceneLights& Lights);

    const tp::effect_lib::EffectDrawLists& GetDrawLists(void) const noexcept { return m_DrawLists; }
    const tp::effect_lib::EffectTextures& GetTextures(void) const noexcept { return m_Textures; }
    const tp::effect_lib::CEffectMan& GetEffects(void) const noexcept { return m_Effects; }

    /** @brief Ends all effects and lets go of the PACKs, but for the common one. 0x140358180 and 0x140359260 (read). */
    void Clear(void);

    /** @brief The same with the common PACK, before the resource manager ends. */
    void Finalize(void);

private:
    static constexpr uint32_t kMaxItems = 512; // of a group
    static constexpr uint32_t kUngrouped = kGroupCount;

    struct Item
    {
        const LevelEffect* m_pRecord = nullptr;
        tp::effect_lib::CEffectHandle m_Effect; // +0x08
        bool m_bIsStarted = false;              // +0x0C
    };

    struct EffectPack
    {
        std::string m_Name;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        const tp::eft::ResEfd* m_pFile = nullptr; // in m_Pack, once that is there
        std::vector<const char*> m_Names;         // of efd_info.bxon, null for a row without one
        bool m_bIsCommon = false;
        bool m_bIsNumbered = false; // its numbers are in m_Numbers
    };

    /** @brief Where CreateByNumber finds an effect. */
    struct NumberedEffect
    {
        const tp::eft::ResEfd* m_pFile = nullptr;
        int32_t m_Effect = -1;
    };

    SnowEffectMan(void) = default;

    /**
     * @brief Finds the files in the PACKs that have come, and the numbers of their effects. The later one counts: inferred, for what fills
     * retail's table (0x1432F5E20) was not seen.
     */
    void OpenPacks(void);
    static void ReadNames(EffectPack& Pack);
    const EffectPack* FindPack(const std::string& Name) const noexcept;
    void Start(std::vector<Item>& Items);

    /** @brief The number of the effect that a row of the PACK's list names, -1 for none. 0x1407E1590 (read) looks them all up at once. */
    static int32_t FindEffect(const EffectPack& Pack, uint32_t Row);

    std::vector<EffectPack> m_Packs; // in the order in which they were asked for
    std::string m_LevelName;         // of the one with the effects of the level's records
    EffectNumbers m_Tables;
    EffectOtherNames m_OtherNames;
    std::unordered_map<uint32_t, NumberedEffect> m_Numbers;
    std::array<std::vector<Item>, kGroupCount + 1> m_Items; // +0x108, and one more for those without a group
    tp::effect_lib::CEffectMan m_Effects;
    tp::effect_lib::EffectTextures m_Textures;
    tp::effect_lib::EffectDrawLists m_DrawLists;
    std::vector<tp::rs::GroupLight> m_Lamps;
};
