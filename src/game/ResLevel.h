#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

#include "game/LevelWorkID.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/math/KMath.h"
#include "libtp/res/Resource.h"
#include "libtp/xon/Bxon.h"

/**
 * @brief What a record of a level is. The numbers are retail's: 0x140661580 (read) fills a table of functions by them. The names are ours,
 * after the structures that those functions fill, whose names are retail's (RTTI). How often each comes: docs/formats/levels.md.
 */
enum class LevelRecordType : uint32_t
{
    RectangleLight = 6,
    StaticMesh = 8,
    PointLight = 10,
    SpotLight = 11,
    Effect = 12,
    Sound = 13,
    ClipBoxes = 15,
    LocalSkyLight = 16,
    Gimmick = 17, // no shipped level has one
    EmtGimmick = 18,
    GrayBoxCube = 19, // retail does nothing with the three gray boxes
    GrayBoxCylinder = 20,
    GrayBoxStair = 21,
    LadderEnd = 23,
    EventBox = 24,
    EventCylinder = 25,
    EnvironmentArea = 26,
    Character = 27,
    Object = 28,
    ActorPointLight = 29, // no shipped level has one of these two
    ActorSpotLight = 30,
};

/** @brief What every record starts with. The layouts here are read in the functions named beside them; the names are ours. */
struct LevelRecord
{
    static constexpr uint32_t kLayerShift = 24;

    LevelRecordType m_Type;
    uint32_t m_Id; // its highest byte is the layer; no two records of a kind in a level have the same (measured)
};

/** @brief A box that is turned, by its middle and half its lengths. */
struct LevelBox
{
    tp::K_MATH::CVector m_Center;
    tp::K_MATH::CQuaternion m_Rotation;
    tp::K_MATH::CVector m_HalfSize;
};

/** @brief 0x140661B80. A shining rectangle: 0x1403F4670 puts it with CLightMan's ReserveRectangleLight. */
struct LevelRectangleLight : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    float m_Width;     // which of the two lengths is which is inferred
    float m_Unknown28; // not used and always 1: with its neighbours the scale of a flat plane (inferred)
    float m_Height;
    float m_Color[4];
    float m_Intensity;
};

/** @brief How a mesh goes away in front of the camera. 0x1400EF720 (read). */
struct LevelMeshFade
{
    float m_Near; // this near and nearer nothing of it is left
    float m_Far;  // from here on all of it is there
    float m_OffsetY;
    float m_HalfHeight; // a camera further above or below than this does not count
};

/** @brief 0x1400F30D0. "Not used" means here: by that function, by 0x14061B130 and by 0x1400F19B0. */
struct LevelStaticMesh : LevelRecord
{
    static constexpr uint8_t kNeverInstanced = 1;

    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    float m_Scale;
    tp::xon::hash_utf8_ptr m_PackName;
    float m_Unknown30[5];  // not used: 3, three greys and a 1 in nearly every record
    float m_Unknown44[3];  // kept with the mesh; what for was not seen
    LevelMeshFade m_CameraFade;
    uint8_t m_Unknown60[4]; // not used
    uint8_t m_Kind_maybe;   // 1: has a lightmap, never one of many; 2: in Enlighten without one; 0 and 3: not in it
    uint8_t m_Unknown65;    // not used
    uint8_t m_bCastsShadow; // 0x1403D0E60 for a mesh of its own, 0x14061DA30 for one of many
    uint8_t m_bFades_maybe; // on the list of the meshes that go away, but m_CameraFade counts only with the next one
    uint8_t m_bCameraFade;
    uint8_t m_Filler[3];
};

/** @brief 0x140661D30. */
struct LevelPointLight : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation; // not used
    float m_Range;                      // inferred, as is the intensity
    float m_Color[4];
    float m_Intensity;
    uint8_t m_bCastsShadow_maybe; // 0 in every record
    uint8_t m_bOnlyBounced;       // it goes to CLightMan's ReserveStaticGIPointLight (0x1403F4840)
    uint8_t m_Filler[2];
};

/** @brief 0x140663290. */
struct LevelSpotLight : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation; // the light points along (0, -1, 0) turned by it
    float m_InnerAngle;                 // radians; inner and outer are inferred from their values
    float m_OuterAngle;
    float m_Range;
    float m_Color[4];
    float m_Intensity;
    float m_ConstantBias; // of the shadow, as the next three: 0x14066349E, then 0x1403F4F90
    float m_SlopeScaleBias;
    float m_NormalOffsetScale;
    float m_CameraBias;
    uint8_t m_bCastsShadow;
    uint8_t m_ShadowMapSize; // 0 is 1024, 1 is 512, anything else 256
    uint8_t m_Filler[2];

    uint32_t GetShadowMapSize(void) const noexcept { return m_ShadowMapSize == 0 ? 1024u : m_ShadowMapSize == 1 ? 512u : 256u; }
};

/** @brief 0x140661970, which hands it to SnowEffectMan (0x140356C30). */
struct LevelEffect : LevelRecord
{
    static constexpr int32_t kNoGroup = -1;

    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    float m_Scale;     // inferred
    uint32_t m_Number; // of the effect (inferred)
    int32_t m_Group;   // 0 to 7, or none, which has a list of its own (read)
};

/** @brief 0x140661B20, which hands it to CAudioMan (0x1403C90A0): a sound that comes from a place. */
struct LevelSound : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation; // not used
    uint32_t m_Number;
    float m_Unknown28; // always 1
};

/** @brief 0x14061F900: while the camera is at m_Center, nothing is drawn in m_Boxes (tp::gx::SceneClipBox; 0x14061FC50, read). */
struct LevelClipBoxes : LevelRecord
{
    static constexpr uint32_t kMaxBoxes = 32; // 0x14061F900 has room for so many

    tp::K_MATH::CVector m_Position; // not used
    tp::K_MATH::CQuaternion m_Rotation;
    tp::K_MATH::CVector m_Center;
    tp::K_MATH::CVector m_HalfSize;
    uint32_t m_BoxCount;
    tp::fnd::RelPtr<LevelBox> m_Boxes;
};

/** @brief 0x1400EF050 keeps it, 0x1400F13D0 makes a tp::gx::SceneLocalSkyLight of it. */
struct LevelLocalSkyLight : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    tp::xon::hash_utf8_ptr m_PackName;
    float m_Intensity; // 256 in all three
    uint8_t m_bCorrectsParallax;
    uint8_t m_Filler[3];
    tp::K_MATH::CVector m_CaptureOffset; // from m_Position: where the picture was taken (inferred)
    LevelBox m_Box;                      // from m_Position too: where the light is used
};

/** @brief 0x1400F2F00. */
struct LevelGimmick : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CVector m_Angles; // degrees
    tp::K_MATH::CVector m_Scale;
    tp::xon::hash_utf8_ptr m_Name;
};

/** @brief 0x1400F33D0, which takes only those that have a number and whose m_Kind is 1. */
struct LevelEmtGimmick : LevelRecord
{
    static constexpr uint8_t kPlayed = 1;

    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    float m_Scale;
    tp::xon::hash_utf8_ptr m_Name;
    int32_t m_Number;
    uint8_t m_Unknown34[3];
    uint8_t m_Kind;
    uint8_t m_Unknown38;
    uint8_t m_Filler[3];
};

/** @brief Types 19 to 21, blocks that stand for a map not yet built. Only levels that no map asks for have them. */
struct LevelGrayBox : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CVector m_Angles; // degrees
    tp::K_MATH::CVector m_Size;
    tp::xon::hash_utf8_ptr m_Name;
};

/** @brief 0x1400EEFD0: the lower or the upper end of a ladder. */
struct LevelLadderEnd : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CVector m_Angles; // degrees
    int32_t m_Ladder;             // both ends have the same number
    float m_Unknown24;            // not used
};

/** @brief 0x140662F10: a place the scripts watch, by its number. */
struct LevelEventBox : LevelRecord
{
    uint32_t m_Number;
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CVector m_Angles; // degrees
    tp::K_MATH::CVector m_HalfSize;
    float m_DebugColor[4];
    uint8_t m_bHeightCounts; // else the place reaches up and down for ever
    uint8_t m_Filler[3];
};

/** @brief 0x1406630E0: the same with another shape, of two lengths. */
struct LevelEventCylinder : LevelRecord
{
    uint32_t m_Number;
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CVector m_Angles; // degrees
    float m_Radius;
    float m_HalfHeight;
    float m_DebugColor[4];
    uint8_t m_bHeightCounts;
    uint8_t m_Filler[3];
};

/** @brief 0x1406627F0: inside, the surroundings are another pattern of the map's (0x14040F7C0). */
struct LevelEnvironmentArea : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CVector m_Angles; // degrees
    tp::K_MATH::CVector m_HalfSize;
    float m_DebugColor[4];
    uint32_t m_Pattern;
    float m_BlendSeconds_maybe;
    uint8_t m_Unknown44;
    uint8_t m_Filler[3];
};

/** @brief 0x140662C90: a CScriptMan::SnowLevelPosActorSeed, a place where the scripts can put a character. */
struct LevelCharacter : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    tp::xon::hash_utf8_ptr m_Name;
    int32_t m_Group;
    int32_t m_Number;
    uint8_t m_bNoGroup; // then the group does not count
    uint8_t m_Filler[3];
};

/** @brief 0x140662A10: the same for an object. */
struct LevelObject : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    tp::xon::hash_utf8_ptr m_Name;
    int32_t m_Group;
    int32_t m_Number;
};

/** @brief 0x140661F40: a light that is an actor, so that scripts can find it by its name. */
struct LevelActorPointLight : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation; // not used
    uint32_t m_Unknown24;               // not used
    tp::fnd::RelPtr<char> m_Name;
    uint32_t m_Unknown2C[3];
    float m_Unknown38;
    float m_Color[4];
    float m_Unknown4C;
};

/** @brief 0x140662240. */
struct LevelActorSpotLight : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    uint32_t m_Unknown24; // not used
    tp::fnd::RelPtr<char> m_Name;
    uint32_t m_Unknown2C[3];
    float m_Shadow[4];
    float m_Unknown48[3];
    float m_Color[4];
    float m_Unknown64;
    uint8_t m_bCastsShadow;
    uint8_t m_ShadowMapSize; // as in LevelSpotLight
    uint8_t m_Filler[2];
};

static_assert(sizeof(LevelBox) == 0x28);
static_assert(sizeof(LevelRectangleLight) == 0x44);
static_assert(sizeof(LevelStaticMesh) == 0x6C);
static_assert(offsetof(LevelStaticMesh, m_CameraFade) == 0x50);
static_assert(offsetof(LevelStaticMesh, m_Kind_maybe) == 0x64);
static_assert(sizeof(LevelPointLight) == 0x40);
static_assert(sizeof(LevelSpotLight) == 0x58);
static_assert(sizeof(LevelEffect) == 0x30);
static_assert(sizeof(LevelSound) == 0x2C);
static_assert(sizeof(LevelClipBoxes) == 0x44);
static_assert(sizeof(LevelLocalSkyLight) == 0x68);
static_assert(sizeof(LevelGimmick) == 0x34);
static_assert(sizeof(LevelEmtGimmick) == 0x3C);
static_assert(sizeof(LevelGrayBox) == 0x34);
static_assert(sizeof(LevelLadderEnd) == 0x28);
static_assert(sizeof(LevelEventBox) == 0x44);
static_assert(sizeof(LevelEventCylinder) == 0x40);
static_assert(sizeof(LevelEnvironmentArea) == 0x48);
static_assert(sizeof(LevelCharacter) == 0x38);
static_assert(sizeof(LevelObject) == 0x34);
static_assert(sizeof(LevelActorPointLight) == 0x50);
static_assert(sizeof(LevelActorSpotLight) == 0x6C);

/** @brief The payload of a .blvl. The type name and id are retail's; the three tables are read in 0x140661750. */
struct LevelData
{
    static constexpr uint32_t kTypeId = 0x493F8C60;

    struct Group
    {
        uint8_t m_Id;
        uint8_t m_Filler[3];
        uint32_t m_RecordCount;
        tp::fnd::RelPtr<tp::fnd::RelPtr<LevelRecord>> m_Records;
    };

    struct Layer
    {
        xp::LevelWorkID m_Id;
        uint8_t m_Filler[3];
        uint32_t m_GroupCount;
        tp::fnd::RelPtr<Group> m_Groups;
    };

    uint32_t m_LayerCount;
    tp::fnd::RelPtr<Layer> m_Layers;

    /** @brief Calls Visit(Layer, Group, Record) for every record, in the order of the file: the loops of 0x140661750. */
    template <typename Visitor>
    void ForEachRecord(const Visitor& Visit) const
    {
        for (uint32_t LayerIndex = 0; LayerIndex < m_LayerCount; ++LayerIndex)
        {
            const Layer& CurrentLayer = m_Layers.Get()[LayerIndex];

            for (uint32_t GroupIndex = 0; GroupIndex < CurrentLayer.m_GroupCount; ++GroupIndex)
            {
                const Group& CurrentGroup = CurrentLayer.m_Groups.Get()[GroupIndex];

                for (uint32_t Index = 0; Index < CurrentGroup.m_RecordCount; ++Index)
                {
                    Visit(CurrentLayer, CurrentGroup, *CurrentGroup.m_Records.Get()[Index].Get());
                }
            }
        }
    }
};

static_assert(sizeof(LevelData::Group) == 12);
static_assert(sizeof(LevelData::Layer) == 12);

/** @brief The size of a record of this kind, or 0 for a kind that is not known. Ours. */
size_t GetRecordSize(LevelRecordType Type) noexcept;

/** @brief The name in a record, a PACK's or, for a light that is an actor, its own; null for a kind that names nothing. Ours. */
const char* GetRecordName(const LevelRecord& Record) noexcept;

/** @brief A .blvl of a loaded PACK: what stands where. Class name from RTTI. */
class ResLevel final : public tp::res::Resource
{
public:
    static std::unique_ptr<tp::res::Resource> Create(void) { return std::make_unique<ResLevel>(); }

    void Init(void) override;
    void Release(void) override { m_pLevel = nullptr; }

    /** @brief Null when the document is of another type or damaged. */
    const LevelData* GetLevel(void) const noexcept { return m_pLevel; }

private:
    const LevelData* m_pLevel = nullptr; // +0xC8
};
