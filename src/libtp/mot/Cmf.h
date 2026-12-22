#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "libtp/math/KMath.h"

namespace tp::mot
{

/**
 * @brief Which of the two motion managers asks. Retail has the code that reads and plays motions twice, once in libtp and once, older, in
 * the game, with small differences.
 */
enum class Engine
{
    Libtp,
    Older,
};

/**
 * @brief The start of a CMF, the motion of one skeleton (docs/formats/motion.md). Every place is counted from the start of the CMF. The
 * format has no type information; the magic is retail's, the names of the fields are ours. Read in 0x1408435F0, 0x1408439A0, 0x140843870,
 * 0x140842880, 0x140403660, 0x140846050 and 0x140846870.
 */
struct CmfHeader
{
    enum Flag : uint32_t
    {
        Unknown01 = 0x1, // in 1,908 motions, of which some end as they begin and some do not
        Loops = 0x2,     // starts again at the end, unless who plays it says otherwise
    };

    static constexpr uint8_t kFirstVersionWithNames = 3;
    static constexpr uint32_t kNameSize = 64;
    static constexpr uint32_t kBoneNameSize = 32;

    char m_Magic[3]; // "CMF"
    uint8_t m_Version;
    uint16_t m_FrameCount; // 60 make a second
    uint16_t m_BoneCount;
    uint32_t m_Flags;
    char m_Name[kNameSize];
    uint8_t m_MovedBones[32]; // a bit for each bone
    float m_StartRotation[4]; // where the motion begins, a quaternion, x y z w: 0x140403660 makes a matrix of it and the next one
    float m_StartPosition[3]; // in version 3 the first value of the first track (measured)
    float m_Unknown88[3];     // 1 in all but 22 of 26,840 motions; perhaps a size
    uint32_t m_Rotations;
    uint32_t m_Positions;
    uint32_t m_Scales; // 0 for a motion without
};

static_assert(offsetof(CmfHeader, m_MovedBones) == 0x4C);
static_assert(offsetof(CmfHeader, m_StartRotation) == 0x6C);
static_assert(offsetof(CmfHeader, m_Rotations) == 0x94);
static_assert(sizeof(CmfHeader) == 0xA0); // from version 3 on, the place of the bones' names follows, kBoneNameSize bytes each

/**
 * @brief A motion inside bytes that belong to somebody else. Every bone has a track of rotations, one of positions and one of sizes, or
 * none, and a track has values only at some frames. Retail reads the file in place; ours checks it once. The name is ours.
 */
class Cmf
{
public:
    static constexpr int32_t kNoTrack = -1;

    Cmf(void) = default;

    /** @brief A part that is no CMF, or whose tracks reach past its end, is no motion. */
    explicit Cmf(std::span<const uint8_t> File) noexcept;

    bool IsValid(void) const noexcept { return m_pHeader != nullptr; }
    const CmfHeader* GetHeader(void) const noexcept { return m_pHeader; }
    const char* GetName(void) const noexcept { return m_pHeader != nullptr ? m_pHeader->m_Name : ""; }
    int32_t GetFrameCount(void) const noexcept { return m_pHeader != nullptr ? m_pHeader->m_FrameCount : 0; }
    int32_t GetTrackCount(void) const noexcept { return m_pHeader != nullptr ? m_pHeader->m_BoneCount : 0; }

    /** @brief 0x140846870 (read). */
    bool Loops(void) const noexcept { return m_pHeader != nullptr && (m_pHeader->m_Flags & CmfHeader::Loops) != 0; }

    /** @brief Where the motion begins, as its header says it. 0x140403660 (read). */
    K_MATH::CMatrix GetStartMatrix(void) const noexcept;

    /** @brief Whether any bone has sizes. 0x1408403E0 (read), which looks again at every step. */
    bool HasScales(void) const noexcept { return m_bHasScales; }

    /** @brief The bit of a bone. 0x1408403A0 (read). */
    bool Moves(int32_t Bone) const noexcept;

    /** @brief The name of the bone that a track moves, or null before version 3, whose tracks go by the bones' numbers. */
    const char* GetTrackName(int32_t Track) const noexcept;

    /** @brief The track for a bone, by its name or before version 3 by its number, or kNoTrack. Inlined in 0x140842880 (read). */
    int32_t FindTrack(int32_t Bone, const char* BoneName) const noexcept;

    /**
     * @brief What a track says at a frame, a straight line between two of its values. False without touching Result for a bone without
     * such a track. Rotations 0x1408435F0 and 0x140403D20, positions 0x1408439A0 and 0x1404040D0, sizes 0x140843870 and 0x140403FA0 (read).
     */
    bool GetRotation(int32_t Track, float Frame, Engine Reader, K_MATH::CQuaternion& Result) const noexcept;
    bool GetPosition(int32_t Track, float Frame, K_MATH::CVector& Result) const noexcept;
    bool GetScale(int32_t Track, float Frame, K_MATH::CVector& Result) const noexcept;

    /** @brief The first track as a matrix: where the motion takes the whole model. 0x1408434E0 and 0x140403B70 (read). */
    K_MATH::CMatrix GetRoot(float Frame, Engine Reader) const noexcept;

private:
    /** @brief A number of frames, as many frames in rising order, a filler if needed, then the values. */
    struct Track
    {
        const uint16_t* m_pFrames = nullptr;
        const uint8_t* m_pValues = nullptr;
        int32_t m_Count = 0;
    };

    Track GetTrack(uint32_t Table, int32_t Index) const noexcept;
    bool HasWholeTracks(size_t FileSize, uint32_t Table, size_t ValueSize) const noexcept;
    bool GetVector(uint32_t Table, int32_t Index, float Frame, K_MATH::CVector& Result) const noexcept;
    int32_t FindKey(const Track& Source, float Frame, float& Passed) const noexcept;

    const CmfHeader* m_pHeader = nullptr;
    bool m_bHasScales = false;
};

} // namespace tp::mot
