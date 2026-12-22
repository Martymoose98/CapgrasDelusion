#pragma once

#include <cstdint>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/math/KMath.h"

namespace tp::effect_lib
{

/**
 * @brief The start of an EMT animation, "EVMT" in a file. Read in 0x1403D0160 and 0x1403D01F0. The name EMT is retail's (CEmtManager,
 * CEmtPlayer); the names of the fields are ours.
 */
struct EmtHeader
{
    /** @brief One value over time. Read in 0x1408CBE00. */
    struct Curve
    {
        enum Flag : uint32_t
        {
            Constant = 0x01,   // m_Values is the value itself, a float
            SampleMask = 0x06, // how a sample is stored
            SampleByte = 0x02,
            SampleShort = 0x04,
            SampleFloat = 0x06,
            Sparse = 0x18, // not every frame has a sample: m_Keys has the frames of those there are
            SparseByte = 0x08,
            Jumps = 0x60, // some samples have no passage to the next one: m_Jumps has their numbers
            JumpsByte = 0x20,
            Scaled = 0x80,
        };

        uint32_t m_Flags;
        fnd::RelPtr<uint32_t> m_Values; // the number of samples, then the samples
        fnd::RelPtr<uint32_t> m_Keys;   // like that, in bytes or in two bytes each, as are the jumps
        fnd::RelPtr<uint32_t> m_Jumps;
        float m_Factor; // of a scaled curve: sample * factor + offset
        float m_Offset;
    };

    struct Length
    {
        uint32_t m_FrameCount; // between the samples, of which there is one more
        float m_FrameRate_maybe;
    };

    /** @brief The nodes' names: where each begins in the text behind it. Read in 0x1403CECA0. */
    struct Names
    {
        fnd::RelPtr<uint16_t> m_Offsets;
        fnd::RelPtr<char> m_Text;
    };

    struct Nodes
    {
        uint32_t m_Count;
        fnd::RelPtr<Names> m_Names;
        fnd::RelPtr<fnd::RelPtr<Curve>> m_Curves; // m_CurvesPerNode for every node
        fnd::RelPtr<uint32_t> m_Lengths;
    };

    char m_Magic[4];
    uint16_t m_VersionMajor;
    uint16_t m_VersionMinor;
    fnd::RelPtr<Length> m_Length;
    uint32_t m_CurvesPerNode;
    fnd::RelPtr<Nodes> m_Nodes;
};

static_assert(sizeof(EmtHeader::Curve) == 24);
static_assert(sizeof(EmtHeader) == 20);

/** @brief Plays a node of an EMT animation. Class name from RTTI (vtable 0x140D06090), with CEmtManager (0x140D06080) in it. */
class CEmtPlayer
{
public:
    /** @brief A player without an animation: GetMatrix then says no. */
    CEmtPlayer(void) = default;

    /** @brief @param Bytes the whole file, @param Header its start. A damaged file leaves the player without an animation. */
    CEmtPlayer(const capgras::ByteRange& Bytes, const EmtHeader* Header, uint32_t Node = 0) noexcept;

    /** @brief How many nodes an animation has, 0 for a damaged one. 0x1403CED70. */
    static uint32_t GetNodeCount(const capgras::ByteRange& Bytes, const EmtHeader* Header) noexcept;

    /** @brief The name of a node, or an empty text. 0x1403CECA0 (read). */
    static const char* GetNodeName(const capgras::ByteRange& Bytes, const EmtHeader* Header, uint32_t Node) noexcept;

    /** @brief In frames, of which 60 make a second. 0x1403CEEA0 (read). */
    float GetLength(void) const noexcept { return static_cast<float>(m_FrameCount); }

    /**
     * @brief Position * rotation at a time in frames, or false while the node is hidden. 0x1408CCE30 (read). It reads the scale too, but
     * then puts the position into the same place.
     */
    bool GetMatrix(float Frame, K_MATH::CMatrix& Result) const noexcept;

private:
    enum CurveIndex
    {
        CurveIndex_Scale = 0,
        CurveIndex_Rotation = 3,
        CurveIndex_Position = 6,
        CurveIndex_Visibility = 9,
        CurveIndex_Count = 10,
    };

    void GetSamples(int Index, float Frame, float& Now, float& Next) const noexcept;
    float GetValue(int Index, float Frame) const noexcept;

    const EmtHeader::Curve* m_pCurves[CurveIndex_Count] = {};
    uint32_t m_FrameCount = 0;
};

} // namespace tp::effect_lib
