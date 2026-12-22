#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "libtp/mot/BonePose.h"

namespace tp::mot
{

/**
 * @brief The start of a CJF, a skeleton (docs/formats/motion.md). Every place is counted from the start of the file. The format has no type
 * information; the magic is retail's, the names of the fields are ours. Read in 0x14086F520, 0x140844810, 0x140845360, 0x1408430A0 and
 * 0x140843120.
 */
struct CjfHeader
{
    enum Flag : uint16_t
    {
        InheritsScale = 0x1, // a bone's size also makes its children larger; only seven shipped files say so
    };

    /** @brief How far the vertices of the model reach in the rest pose (measured). */
    struct Bounds
    {
        float m_BoxMin[3];
        float m_BoxMax[3];
        float m_SphereCenter[3];
        float m_SphereRadius;
    };

    struct BoneName
    {
        static constexpr size_t kSize = 32;

        uint32_t m_Index; // the bone's own number, but in the models of the older engine another one
        char m_Name[kSize];
    };

    char m_Magic[4]; // "CJF" and 1
    char m_Name[32];
    uint16_t m_BoneCount;
    uint16_t m_Flags;
    uint32_t m_Bounds;
    uint32_t m_BoneNames;
    uint32_t m_Lengths;      // a float for each bone: how far it is to its first child
    uint32_t m_Hierarchy;    // int16_t: every bone's parent, then every bone's first child, then every bone's next sibling
    uint32_t m_RestMatrices; // from the bone to the model, the translation in the last row
    uint32_t m_InverseRestMatrices;
    uint32_t m_RestPose; // BonePose
};

static_assert(sizeof(CjfHeader::Bounds) == 40);
static_assert(sizeof(CjfHeader::BoneName) == 36);
static_assert(offsetof(CjfHeader, m_BoneCount) == 0x24);
static_assert(sizeof(CjfHeader) == 0x44);

/** @brief A skeleton inside bytes that belong to somebody else. Retail reads the file in place; ours checks it once. The name is ours. */
class Cjf
{
public:
    static constexpr int32_t kNoBone = -1;
    static constexpr int32_t kMaxBones = 256; // the size of retail's tables on the stack

    /** @brief How many units a metre has. 0x1413A563C, 100 in the program's file and 1 from its start on (0x140405E70, read). */
    static constexpr float kUnitsPerMetre = 1.0f;

    Cjf(void) = default;

    /** @brief A file that is no CJF, reaches past its end or whose bones go round in a circle has no bones. */
    explicit Cjf(std::span<const uint8_t> File);

    bool IsValid(void) const noexcept { return m_pHeader != nullptr; }
    int32_t GetBoneCount(void) const noexcept { return m_pHeader != nullptr ? m_pHeader->m_BoneCount : 0; }
    const char* GetName(void) const noexcept { return m_pHeader != nullptr ? m_pHeader->m_Name : ""; }
    bool InheritsScale(void) const noexcept { return m_pHeader != nullptr && (m_pHeader->m_Flags & CjfHeader::InheritsScale) != 0; }

    const char* GetBoneName(int32_t Bone) const noexcept { return m_pNames[Bone].m_Name; }

    /** @brief A quarter of a metre for a bone without one: 0x1408446C0 and the older 0x1403FE130 (read) write that into the file. */
    float GetLength(int32_t Bone) const noexcept { return m_pLengths[Bone] > 0.0f ? m_pLengths[Bone] : kUnitsPerMetre * kDefaultLength; }

    /** @brief The bone above this one, or kNoBone. */
    int32_t GetParent(int32_t Bone) const noexcept { return m_pParents[Bone]; }

    /** @brief The first of the bones right below this one, or kNoBone. */
    int32_t GetFirstChild(int32_t Bone) const noexcept { return m_pParents[GetBoneCount() + Bone]; }

    /** @brief A bone by its name, whatever the case of its letters, or kNoBone. 0x1408430A0 (read). */
    int32_t FindBone(const char* Name) const noexcept;

    /** @brief A bone and all below it, each before its children. 0x140843120 and 0x1408437E0 (read), which leave the bone itself out. */
    std::vector<int32_t> GetBranch(int32_t Bone) const;

    /** @brief The bones in an order in which every parent comes before its children; in the file it need not. Ours. */
    std::span<const uint8_t> GetOrder(void) const noexcept { return m_Order; }

    /** @brief The rest pose, a bone seen from its parent. */
    std::span<const BonePose> GetRestPose(void) const noexcept;

    /** @brief From the model's space to the bone's, in the rest pose. Turned round as 0x140844810 does (read). */
    K_MATH::CMatrix GetInverseRestMatrix(int32_t Bone) const noexcept;

private:
    static constexpr float kDefaultLength = 0.25f;

    bool FindOrder(int32_t Count);

    const CjfHeader* m_pHeader = nullptr;
    const CjfHeader::BoneName* m_pNames = nullptr;
    const float* m_pLengths = nullptr;
    const int16_t* m_pParents = nullptr;
    const float* m_pInverseRestMatrices = nullptr;
    const BonePose* m_pRestPose = nullptr;
    std::vector<uint8_t> m_Order;
};

} // namespace tp::mot
