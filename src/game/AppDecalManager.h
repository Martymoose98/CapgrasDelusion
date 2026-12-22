#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/gx/SceneDecal.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/xon/Bxon.h"

/** @brief How a decal of one kind is made. A row of decal_generate_param.bxon; read in 0x14006CDB0, the names of the fields are ours. */
struct DecalGenerateParam
{
    int32_t m_LifeFrames;    // +0x00, 0 for ever
    int32_t m_FadeFrames;    // +0x04
    float m_Height;          // +0x08, half of the box's, metres
    float m_Angles[3];       // +0x0C, radians
    float m_AngleSpread[3];  // +0x18, by chance so much more or less
    float m_Width;           // +0x24, half of it
    float m_Length;          // +0x28
    float m_SizeSpread;      // +0x2C, percent, by chance
    float m_AngleStart;      // +0x30, see SceneDecal
    float m_AngleEnd;        // +0x34
    float m_HeightStart;     // +0x38
    float m_HeightEnd;       // +0x3C
    float m_AppearSeconds;   // +0x40
    float m_AppearDissolve;  // +0x44, how it becomes whole in that time: a power, 0 for not at all
    float m_AppearGrow;      // +0x48, the same for its size
    float m_VanishSeconds;   // +0x4C, instead of m_FadeFrames
    float m_VanishDissolve;  // +0x50
    float m_VanishShrink;    // +0x54
    uint16_t m_Material;     // +0x58, one of DecalSystemParam::m_Materials
    uint8_t m_List;          // +0x5A, one of DecalSystemParam::m_Lists
    uint8_t m_Unused5B;      //
    float m_Color[4];        // +0x5C
    float m_Light[4];        // +0x6C
    float m_LightFactor;     // +0x7C
    float m_Opacity;         // +0x80
    float m_Thickness;       // +0x84
    float m_CylinderRate;    // +0x88
};

static_assert(offsetof(DecalGenerateParam, m_Color) == 0x5C && sizeof(DecalGenerateParam) == 140);

/** @brief The payload of decal_generate_param.bxon. The type's name and number are the file's. */
struct DecalGenerateParamTable
{
    static constexpr uint32_t kTypeId = 0xF67577FA;

    uint32_t m_Count;
    tp::fnd::RelPtr<DecalGenerateParam> m_Params;
};

/** @brief The payload of decal_system_param.bxon. The type's name and number are the file's. */
struct DecalSystemParam
{
    static constexpr uint32_t kTypeId = 0x4DE86BD9;
    static constexpr size_t kLists = 4;
    static constexpr size_t kMaterials = 24;

    struct List
    {
        int32_t m_Limit; // so many decals at once, below 1 for any number
        uint8_t m_Unknown04;
        uint8_t m_Unused05[3];
    };

    struct Material
    {
        uint32_t m_Hash;
        tp::fnd::RelPtr<char> m_Pack; // "effect/decal/dcl_blood_01"
        tp::fnd::RelPtr<char> m_Name; // "blood_01", with which the names of its pictures begin
    };

    List m_Lists[kLists];
    Material m_Materials[kMaterials];
};

static_assert(offsetof(DecalSystemParam, m_Materials) == 32 && sizeof(DecalSystemParam) == 320);

/**
 * @brief What is painted on the ground and on walls while the game goes on: blood. Class name from RTTI (vtable 0x140ABEA88). Not built:
 * decals that go along with something (their ActorLocator).
 */
class AppDecalManager
{
public:
    /** @brief Names a decal, also when it is gone. Retail's have a place and a number; 0 names nothing here. */
    using Id = uint32_t;

    enum Option : uint32_t
    {
        Option_None = 0,
        Option_LeavesFeet = 1, // nobody gets bloody feet from it
        Option_Small = 2,      // they do not stay so for long
    };

    static AppDecalManager& GetInstance(void);

    /** @brief Asks for the tables, which stay. */
    void LoadFiles(void);

    /**
     * @brief Paints. 0x14006C360 (read), for callers like 0x140152D80: blood at the place of a hit.
     * @param Kind the row of the table; 7 to 13 are the blood of enemies
     * @param Place its y axis stands on what is painted on
     * @param Delay seconds until it is seen
     * @param Size a factor on its own size. Retail sets it afterwards, at +0x28; that it is for all three axes is inferred
     * @return 0 if there is no such kind, or its pictures are not there yet.
     */
    Id Create(int32_t Kind, const tp::K_MATH::CMatrix& Place, float Delay = 0.0f, uint32_t Options = Option_None,
              float Size = 1.0f);

    bool Has(Id Decal) const noexcept { return Find(Decal) != nullptr; }

    /** @brief A frame. 0x14006DD20 (read). */
    void Update(float Seconds);

    /** @brief All of them go at once, at the end of a map. 0x14006CC30 (read). */
    void Clear(void) noexcept;

    /** @brief Those to be drawn now, in the order in which they were made. */
    std::span<const tp::gx::SceneDecal> GetDecals(void);

    void Finalize(void) noexcept;

private:
    /** @brief AppDecalObject by its type information (vtable 0x140ABECA8). */
    struct Decal
    {
        Id m_Id = 0;
        uint8_t m_List = 0;               // +0x100 of what it was made from
        const DecalGenerateParam* m_pParam = nullptr;
        tp::gx::SceneDecal m_Node;        // +0xF8
        tp::K_MATH::CVector m_Size;       // +0x110
        float m_Delay = 0.0f;             // +0x190
        float m_SecondsLeft = 0.0f;       // +0x150
        float m_Time = 0.0f;              // +0x174, since it began to appear, or to vanish
        float m_FadeLeft = 0.0f;          // +0x15C
        bool m_bVanishes = false;         // +0x14C, and then it is in no list any more
        bool m_bIsOver = false;           // +0x158
    };

    struct Pictures
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        const DecalSystemParam::Material* m_pMaterial = nullptr;
    };

    template <typename T>
    const T* GetTable(const char* FileName) const;

    const Decal* Find(Id Decal) const noexcept;
    void LoadPictures(void);
    bool SetPictures(tp::gx::SceneDecal& Node, uint16_t Material) const;

    static void Vanish(Decal& Which) noexcept;                  // 0x14006E5E0 (read)
    static void UpdateLiving(Decal& Which, float Seconds);      // 0x14006EC70 (read)
    static void UpdateVanishing(Decal& Which, float Seconds);   // 0x14006EA40 (read)

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;       // effect/decal/dcl_all
    std::array<Pictures, DecalSystemParam::kMaterials> m_Pictures; // +0x158
    std::vector<Decal> m_Decals;                                // four lists at +0x190, and one of those that vanish
    std::vector<tp::gx::SceneDecal> m_Shown;
    Id m_LastId = 0;
    bool m_bHasPictures = false;
};
