#pragma once

#include <cstdint>
#include <vector>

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
        uint32_t m_FrameCount;
        float m_FrameRate; // not used: every player takes 60 frames for a second (0x1403D01F0, read)
    };

    /** @brief The nodes' names: where each begins in the text behind it. Read in 0x1403CECA0. */
    struct Names
    {
        fnd::RelPtr<uint16_t> m_Offsets;
        fnd::RelPtr<char> m_Text;
    };

    /** @brief How long one node or camera is, from version 1.2 on. */
    struct OwnLength
    {
        uint32_t m_FrameCount;
        uint32_t m_Unknown4[2];
    };

    /** @brief A table of nodes, or of cameras. */
    struct Nodes
    {
        uint32_t m_Count;
        fnd::RelPtr<Names> m_Names;
        fnd::RelPtr<fnd::RelPtr<Curve>> m_Curves; // the same number for every node
        fnd::RelPtr<OwnLength> m_Lengths;
    };

    char m_Magic[4];
    uint16_t m_VersionMajor;
    uint16_t m_VersionMinor;
    fnd::RelPtr<Length> m_Length;
    uint32_t m_CurvesPerNode;
    fnd::RelPtr<Nodes> m_Nodes;
    uint32_t m_CurvesPerCamera;
    fnd::RelPtr<Nodes> m_Cameras;
};

/** @brief Stands right behind the start in the files that have lights (measured on some of version 1.2). */
struct EmtLightHeader : EmtHeader
{
    uint32_t m_CurvesPerLight;
    fnd::RelPtr<Nodes> m_Lights;
};

static_assert(sizeof(EmtHeader::Curve) == 24);
static_assert(sizeof(EmtHeader::OwnLength) == 12);
static_assert(sizeof(EmtHeader) == 28);
static_assert(sizeof(EmtLightHeader) == 36);

/** @brief The curves of one node or one camera of an animation. Ours; the players of retail hold a pointer into the file. */
class EmtCurves
{
public:
    /**
     * @brief Looks for the curves of a node. False when it is not there or damaged, and then there is nothing to play.
     * @param PerNode how many curves a node has in the file
     * @param Needed how many of them are played
     */
    bool Set(const capgras::ByteRange& Bytes, const EmtHeader* Header, const EmtHeader::Nodes* Table, uint32_t PerNode, uint32_t Node,
             uint32_t Needed);

    uint32_t GetFrameCount(void) const noexcept { return m_FrameCount; }

    /** @brief The samples on both sides of a time. 0x1408CBE00 and 0x1403CEA50 (read). */
    void GetSamples(uint32_t Index, float Frame, float& Now, float& Next) const noexcept;

    /** @brief On the straight line between the two. */
    float GetValue(uint32_t Index, float Frame) const noexcept;

    /** @brief Three curves, one after the other. */
    K_MATH::CVector GetVector(uint32_t First, float Frame) const noexcept;

    /** @brief The same for three angles, which go from sample to sample as a rotation. */
    K_MATH::CQuaternion GetRotation(uint32_t First, float Frame) const noexcept;

private:
    std::vector<const EmtHeader::Curve*> m_Curves;
    uint32_t m_FrameCount = 0;
};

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
    float GetLength(void) const noexcept { return static_cast<float>(m_Curves.GetFrameCount()); }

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

    EmtCurves m_Curves;
};

/** @brief Plays a camera of an EMT animation. cgl::CEmtCameraPlayer by RTTI (vtable 0x140B7D7A8). */
class CEmtCameraPlayer
{
public:
    static constexpr float kFramesPerSecond = 60.0f; // 0x1403D01F0 (read), whatever the file says

    CEmtCameraPlayer(void) = default;

    /** @brief @param Bytes the whole file, @param Header its start. A damaged file leaves the player without an animation. */
    CEmtCameraPlayer(const capgras::ByteRange& Bytes, const EmtHeader* Header, uint32_t Camera = 0);

    /** @brief How many cameras an animation has, 0 for a damaged one. 0x1403CED50. */
    static uint32_t GetCameraCount(const capgras::ByteRange& Bytes, const EmtHeader* Header) noexcept;

    bool IsReady(void) const noexcept { return m_Curves.GetFrameCount() != 0; }

    /** @brief In seconds. 0x1403CEEB0 (read). */
    float GetLength(void) const noexcept { return static_cast<float>(m_Curves.GetFrameCount()) / kFramesPerSecond; }

    /** @brief The time of its last sample. 0x140340E70 (read). */
    float GetEnd(void) const noexcept { return static_cast<float>(m_Curves.GetFrameCount() - 1) / kFramesPerSecond; }

    struct View
    {
        K_MATH::CMatrix m_Matrix;   // looks against its third column
        float m_FieldOfView = 0.0f; // radians
    };

    /** @brief Where it is at a time. 0x1403D0120 and 0x1403CEEC0 (read). */
    View GetView(float Seconds) const noexcept;

private:
    enum CurveIndex
    {
        CurveIndex_Rotation = 0,
        CurveIndex_Position = 3,
        CurveIndex_FieldOfView = 6,
        CurveIndex_Count = 7, // of those that are played; newer files have six more
    };

    EmtCurves m_Curves;
};

/** @brief Plays a light of an EMT animation. cgl::CEmtLightPlayer by RTTI (vtable 0x140B08C10). */
class CEmtLightPlayer
{
public:
    CEmtLightPlayer(void) = default;

    /** @brief @param Bytes the whole file, @param Header its start. Without a light in it there is nothing to play. */
    CEmtLightPlayer(const capgras::ByteRange& Bytes, const EmtHeader* Header, uint32_t Light = 0);

    bool IsReady(void) const noexcept { return m_Curves.GetFrameCount() != 0; }

    struct Light
    {
        K_MATH::CMatrix m_Matrix; // shines against its third column
        float m_Color[3] = {};
        float m_Range = 0.0f;
        float m_Intensity = 0.0f;
        float m_InnerAngle = 0.0f; // radians, across the cone
        float m_Softness = 0.0f;   // the outer angle is wider by half of it
    };

    /** @brief At a time in frames. 0x1403CF2F0 (read). */
    Light GetLight(float Frame) const noexcept;

private:
    enum CurveIndex
    {
        CurveIndex_Kind = 0, // not used where a scene plays it
        CurveIndex_Color = 1,
        CurveIndex_Unknown4 = 4,
        CurveIndex_Rotation = 5,
        CurveIndex_Position = 8,
        CurveIndex_IsSpecular_maybe = 11,
        CurveIndex_Range = 12,
        CurveIndex_Intensity = 13,
        CurveIndex_Unknown14 = 14,
        CurveIndex_Softness = 15,
        CurveIndex_InnerAngle = 16,
        CurveIndex_Count = 17,
    };

    EmtCurves m_Curves;
};

} // namespace tp::effect_lib
