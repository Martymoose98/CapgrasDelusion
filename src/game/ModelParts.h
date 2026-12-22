#pragma once

#include <cstdint>
#include <span>

#include "game/ActorMotion.h"
#include "libtp/math/KMath.h"

/**
 * @brief The file 'CCF' in an .mdvl: places on a model that have a number (docs/formats/kpk.md). Its bones move them as they move the skin.
 * The names are ours: the format has no type information.
 */
struct CcfHeader
{
    /** @brief One of the three points that make up a place: where it is, and the bones that carry it. */
    struct Point
    {
        static constexpr size_t kMaxBones = 4;

        int16_t m_Bones[kMaxBones]; // below 0: none
        float m_Weights[kMaxBones];
        float m_Position[3]; // in the model at rest
    };

    struct Part
    {
        Point m_Origin;
        Point m_Ahead; // its z axis goes there
        Point m_Above; // and its y axis more or less there
    };

    struct Number
    {
        uint16_t m_Number;
        uint16_t m_Unknown2; // 0
    };

    char m_Magic[4]; // "CCF" and 1
    uint32_t m_Count;
    uint32_t m_Parts; // -> Part, one for each number
    // Number m_Numbers[m_Count]
};

static_assert(sizeof(CcfHeader::Part) == 108);
static_assert(sizeof(CcfHeader) == 12);

/** @brief The places on a model. The file has to stay. */
class ModelParts
{
public:
    /** @brief Those that the code or many models agree on. */
    enum Number : int32_t
    {
        Number_WeaponGrip = 0, // of an enemy with a weapon of its own: where it is held, and the far end
        Number_WeaponEnd = 1,
        Number_RightFoot = 4,
        Number_LeftFoot = 5,
        Number_Head = 40, // between the eyes, looking ahead: 0x140197710
        Number_LeftHand = 200,
        Number_RightHand = 201,
        Number_FirstLadder = 1000, // of a map: the two ends of a ladder, one after the other, and so on up to
        Number_AfterLadders = 1128,
    };

    static constexpr int32_t kNone = -1;

    ModelParts(void) = default;

    /** @brief A file that is none, or that reaches past its end, has no parts. */
    explicit ModelParts(std::span<const uint8_t> File) noexcept;

    /** @brief Which one has a number, or kNone. 0x1401547D0 (read). */
    int32_t Find(int32_t Number) const noexcept;

    int32_t GetCount(void) const noexcept { return static_cast<int32_t>(m_Numbers.size()); }
    int32_t GetNumber(int32_t Index) const noexcept { return m_Numbers[static_cast<size_t>(Index)].m_Number; }

    /** @brief One of them in the world, by the bones as they are. 0x1403FD890 (read), which 0x140151F80 calls for all in each frame. */
    tp::K_MATH::CMatrix GetPlace(int32_t Index, const ActorMotion& Motion) const noexcept;

    /** @brief The same of a model that nothing moves, as a map is. */
    tp::K_MATH::CMatrix GetPlaceAtRest(int32_t Index) const noexcept;

private:
    std::span<const CcfHeader::Number> m_Numbers;
    std::span<const CcfHeader::Part> m_Parts;
};
