#pragma once

#include <cstdint>
#include <memory>

#include "libtp/fnd/RelPtr.h"
#include "libtp/math/KMath.h"
#include "libtp/res/Resource.h"

/** @brief What a record of a level is. The numbers are retail's (0x140661580, read), the names ours. */
enum class LevelRecordType : uint32_t
{
    StaticMesh = 8,
    PointLight = 10,
    SpotLight = 11,
};

/** @brief What every record starts with. The layouts here are read in the functions named beside them; the names are ours. */
struct LevelRecord
{
    LevelRecordType m_Type;
    uint32_t m_Id;
};

/** @brief 0x1400F30D0. */
struct LevelStaticMesh : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    float m_Scale;
    uint32_t m_Unknown28;
    tp::fnd::RelPtr<char> m_PackName;
    uint8_t m_Unknown30[0x3C]; // three greys, eight factors and nine bytes; what the last ones choose is not settled
};

/** @brief 0x140661D30. */
struct LevelPointLight : LevelRecord
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation; // not used
    float m_Range;                      // inferred, as is the intensity
    float m_Color[4];
    float m_Intensity;
    uint8_t m_bCastsShadow_maybe;
    uint8_t m_Unknown3D;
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
    float m_Shadow[4];
    uint8_t m_bCastsShadow;
    uint8_t m_ShadowMapSize; // 0 is 1024, 1 is 512, anything else 256
    uint8_t m_Filler[2];
};

static_assert(sizeof(LevelStaticMesh) == 0x6C);
static_assert(sizeof(LevelPointLight) == 0x40);
static_assert(sizeof(LevelSpotLight) == 0x58);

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
        uint8_t m_Id;
        uint8_t m_Filler[3];
        uint32_t m_GroupCount;
        tp::fnd::RelPtr<Group> m_Groups;
    };

    uint32_t m_LayerCount;
    tp::fnd::RelPtr<Layer> m_Layers;
};

static_assert(sizeof(LevelData::Group) == 12);
static_assert(sizeof(LevelData::Layer) == 12);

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
