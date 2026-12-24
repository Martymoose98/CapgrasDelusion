#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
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

    /** @brief Whether a file is on its way; and once a file of places is there, the models in it are asked for. */
    bool IsLoading(void);

    /** @brief Asks for the models in a scene of this map. 0x140419B20 and 0x14041B6F0 (read). */
    void Load(int32_t Scene);

    /** @brief The way of a camera through this map, `<map>_ai<number>.emtl`; not ready if there is none. In 0x1406E44A0 (read). */
    tp::effect_lib::CEmtCameraPlayer FindCamera(int32_t File, uint32_t Camera) const;

    /**
     * @brief One of the ways of cameras that belong to no map, `old_resource/camera/camera_pakl`: they go round whoever stands at their
     * start. In 0x140343870 with 0x140348340 (read).
     */
    tp::effect_lib::CEmtCameraPlayer FindSharedCamera(int32_t Number) const;

    /**
     * @brief A place of this map by its number, out of a file with nothing but places: `<map>_point000.emtl`, whose nodes have the number at
     * the end of their names. 0x140418CF0 with 0x14041A4B0 (read).
     */
    std::optional<tp::K_MATH::CMatrix> FindPoint(int32_t Number) const;

    /** @brief One of the effects of a group, in the order in which they were put up; null for none. 0x14041E060 (read). */
    const tp::effect_lib::CEffect* FindEffect(int32_t Group, size_t Index) const noexcept;

    /** @brief Puts a scene up, as a part of a group. 0x14041C860 and 0x1404278D0 (read). */
    void Set(int32_t Scene, int32_t Group, Kind Only);

    /**
     * @brief The same for a file with nothing but places, `<map>_pos<number>.scrl`: crates, the blocks that can be pushed, and effects.
     * 0x1404182A0 with 0x14041BDB0, and 0x14041CDD0 with 0x140427A80 (read). Of the blocks only the look is built: they stand there.
     */
    void LoadPlaces(int32_t File);
    void SetPlaces(int32_t File, int32_t Group, Kind Only);

    /**
     * @brief Something in a level that has yet to be put up by its number of a scene, which is the group, too. 0x14041BCA0 (read). Not
     * built: those without a number of a scene, which 0x14041C7C0 puts up by themselves.
     * @param Number the script's for a thing; a row of the map's table for somebody
     */
    void AddLevelPlace(int32_t Scene, bool IsThing, const char* pName, int32_t Number, const tp::K_MATH::CMatrix& Place);

    /** @brief 0x14041CF60 (read). */
    void SetLevelPlaces(int32_t Scene);

    /** @brief Takes something of a group away, or all of it. 0x14041C4F0 (read). */
    void RemoveGroup(int32_t Group, Kind Only);

    /** @brief All of a group get one number, by which scripts then speak of them. 0x140429D10 (read). */
    void SetId(int32_t Group, int32_t Id) const;

    /** @brief Somebody or something of a scene by the script's number. 0x140429840 (read). */
    CActor* Find(int32_t Number) const noexcept;

    /** @brief And the number of somebody, or 0. 0x1404298F0 (read). */
    int32_t FindNumber(const CActor& Whom) const noexcept;

    void Clear(void) noexcept;
    void Finalize(void) noexcept;

private:
    struct Item
    {
        int32_t m_Number = 0;
        CActor::Handle m_Actor;
    };

    /** @brief A file of places. CScenePos in retail (from RTTI). */
    struct PlacesFile
    {
        int32_t m_Number = 0;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        bool m_bIsRead = false;
    };

    struct LevelPlace
    {
        int32_t m_Scene = 0;
        bool m_bIsThing = false;
        std::string m_Name;
        int32_t m_Number = 0;
        tp::K_MATH::CMatrix m_Place;
    };

    static std::span<const uint8_t> GetPlaces(const PlacesFile& File);

    /** @brief A thing by its name, or somebody by the row of the map's table. In 0x140427A80 (read). */
    void PutByName(std::string_view Name, int32_t Number, int32_t Group, const tp::K_MATH::CMatrix& Place);

    void PutActor(const NodeName& Name, int32_t Group, const tp::K_MATH::CMatrix& Place);

    /** @brief The bytes of a file, `<map>_<kind><number>.emtl`, or none. */
    std::span<const uint8_t> FindFile(const char* pKind, int32_t Number) const;
    std::span<const uint8_t> FindScene(int32_t Scene) const { return FindFile("emt", Scene); }

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_File;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_SharedCameras;
    std::vector<PlacesFile> m_Places;
    std::vector<LevelPlace> m_LevelPlaces; // +0x22F5E0, and +0x2878A0 for those without a scene
    size_t m_AskedLevelPlaces = 0;         // whose models are on their way
    std::array<std::vector<Item>, kGroupCount> m_Groups; // +0x1D77B8, 0x2040 bytes each
    std::array<std::vector<tp::effect_lib::CEffectHandle>, kGroupCount> m_Effects;
};
