#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "game/CActor.h"
#include "libtp/effect_lib/CParticleStatus.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

namespace tp::effect_lib
{
class CEffect;
}

/**
 * @brief The small scenes of a map that its script puts up and takes away: doors, flags and mill wheels, effects, sounds and lamps, each
 * a node of an EMT file (`<map>_emt<number>.emtl`). In retail a part of CScriptMan with its CSceneEmt and ScriptEmtActor (from RTTI); the
 * name is ours. Built: the effects, and the actors, which all stand still (measured). Doors are CActorDoor, everything else CActorEvent.
 */
class ScriptScenes
{
public:
    static constexpr int32_t kGroupCount = 8;

    /** @brief What a node is, by the beginning of its name; also what the script asks for, 0 for everything. */
    enum class Kind : int32_t
    {
        None = 0,
        Actor = 1,
        Effect = 2,
        Sound = 3,
        Light = 4,
    };

    /** @brief The parts of a node's name: `actor_<model>_<number>`. */
    struct NodeName
    {
        Kind m_What = Kind::None;
        std::string m_Text;   // the model, or the number of an effect or a sound
        int32_t m_Number = 0; // the script's
    };

    static ScriptScenes& GetInstance(void);

    /** @brief 0x140418BD0 (read). */
    static NodeName ReadName(const char* pName);

    /** @brief Asks for the file of all scenes, before the map's script runs. */
    void LoadFiles(void);
    bool IsLoading(void) const noexcept { return m_File && m_File->IsLoading(); }

    /** @brief Asks for the models in a scene of this map. 0x140419B20 and 0x14041B6F0 (read). */
    void Load(int32_t Scene);

    /** @brief The way of a camera through this map, `<map>_ai<number>.emtl`; not ready if there is none. In 0x1406E44A0 (read). */
    tp::effect_lib::CEmtCameraPlayer FindCamera(int32_t File, uint32_t Camera) const;

    /**
     * @brief A place of this map by its number, out of a file with nothing but places: `<map>_point000.emtl`, whose nodes have the number at
     * the end of their names. 0x140418CF0 with 0x14041A4B0 (read).
     */
    std::optional<tp::K_MATH::CMatrix> FindPoint(int32_t Number) const;

    /** @brief One of the effects of a group, in the order in which they were put up; null for none. 0x14041E060 (read). */
    const tp::effect_lib::CEffect* FindEffect(int32_t Group, size_t Index) const noexcept;

    /** @brief Puts a scene up, as a part of a group. 0x14041C860 and 0x1404278D0 (read). */
    void Set(int32_t Scene, int32_t Group, Kind Only);

    /** @brief Takes something of a group away, or all of it. 0x14041C4F0 (read). */
    void RemoveGroup(int32_t Group, Kind Only);

    /** @brief Somebody or something of a scene by the script's number. 0x140429840 (read). */
    CActor* Find(int32_t Number) const noexcept;

    void Clear(void) noexcept;
    void Finalize(void) noexcept;

private:
    struct Item
    {
        int32_t m_Number = 0;
        CActor::Handle m_Actor;
    };

    void PutActor(const NodeName& Name, int32_t Group, const tp::K_MATH::CMatrix& Place);

    /** @brief The bytes of a file, `<map>_<kind><number>.emtl`, or none. */
    std::span<const uint8_t> FindFile(const char* pKind, int32_t Number) const;
    std::span<const uint8_t> FindScene(int32_t Scene) const { return FindFile("emt", Scene); }

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_File;
    std::array<std::vector<Item>, kGroupCount> m_Groups; // +0x1D77B8, 0x2040 bytes each
    std::array<std::vector<tp::effect_lib::CEffectHandle>, kGroupCount> m_Effects;
};
