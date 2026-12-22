#include "libtp/effect_lib/EmtPlayer.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace tp::effect_lib
{

static constexpr char kMagic[4] = { 'E', 'V', 'M', 'T' };
static constexpr float kVisible = 0.5f; // a visibility below it hides the node

using Curve = EmtHeader::Curve;

static uint32_t GetSampleSize(const Curve& Values) noexcept
{
    switch (Values.m_Flags & Curve::SampleMask)
    {
    case Curve::SampleByte:
        return sizeof(uint8_t);
    case Curve::SampleShort:
        return sizeof(uint16_t);
    case Curve::SampleFloat:
        return sizeof(float);
    default:
        return 0;
    }
}

static bool HasTable(const capgras::ByteRange& Bytes, const uint32_t* Table, uint32_t ItemSize) noexcept
{
    return Bytes.Contains(Table, sizeof(uint32_t)) && *Table != 0 &&
           Bytes.Contains(Table, sizeof(uint32_t) + uint64_t{ *Table } * ItemSize);
}

/** @brief Whether a curve lies inside the file. */
static bool IsPlayable(const capgras::ByteRange& Bytes, const Curve* Values, uint32_t FrameCount) noexcept
{
    if (!Bytes.Contains(Values, sizeof(Curve)))
    {
        return false;
    }

    if ((Values->m_Flags & Curve::Constant) != 0)
    {
        return true;
    }

    const uint32_t SampleSize = GetSampleSize(*Values);
    const uint32_t* const Count = Values->m_Values.Get();

    if (SampleSize == 0 || !HasTable(Bytes, Count, SampleSize))
    {
        return false;
    }

    const uint32_t Jumps = Values->m_Flags & Curve::Jumps;

    if (Jumps != 0 && !HasTable(Bytes, Values->m_Jumps.Get(), Jumps == Curve::JumpsByte ? sizeof(uint8_t) : sizeof(uint16_t)))
    {
        return false;
    }

    const uint32_t Sparse = Values->m_Flags & Curve::Sparse;
    const uint32_t* const Keys = Values->m_Keys.Get();

    if (Sparse == 0)
    {
        return *Count >= FrameCount;
    }

    return HasTable(Bytes, Keys, Sparse == Curve::SparseByte ? sizeof(uint8_t) : sizeof(uint16_t)) && *Count >= *Keys;
}

/** @brief The place of the last number that is not above Value, or the first place. 0x1403CE290 for bytes, 0x1403CE2E0 for two (read). */
static uint32_t FindPlace(const uint32_t* Table, bool bBytes, uint32_t Value) noexcept
{
    const auto Find = [Table, Value](const auto* First) -> uint32_t
    {
        const auto* const Above = std::upper_bound(First, First + *Table, Value);

        return Above == First ? 0 : static_cast<uint32_t>(Above - First) - 1;
    };

    return bBytes ? Find(reinterpret_cast<const uint8_t*>(Table + 1)) : Find(reinterpret_cast<const uint16_t*>(Table + 1));
}

static uint32_t ReadNumber(const uint32_t* Table, bool bBytes, uint32_t Place) noexcept
{
    return bBytes ? reinterpret_cast<const uint8_t*>(Table + 1)[Place] : reinterpret_cast<const uint16_t*>(Table + 1)[Place];
}

static float ReadSample(const Curve& Values, uint32_t Index) noexcept
{
    const auto* Samples = reinterpret_cast<const uint8_t*>(Values.m_Values.Get() + 1);
    float Result = 0.0f;

    switch (Values.m_Flags & Curve::SampleMask)
    {
    case Curve::SampleByte:
        Result = Samples[Index];
        break;
    case Curve::SampleShort:
        Result = reinterpret_cast<const uint16_t*>(Samples)[Index];
        break;
    default:
        Result = reinterpret_cast<const float*>(Samples)[Index];
        break;
    }

    return (Values.m_Flags & Curve::Scaled) != 0 ? Result * Values.m_Factor + Values.m_Offset : Result;
}

static bool IsAnimation(const capgras::ByteRange& Bytes, const EmtHeader* Header) noexcept
{
    return Bytes.Contains(Header, sizeof(EmtHeader)) && memcmp(Header->m_Magic, kMagic, sizeof(kMagic)) == 0;
}

/** @brief How many nodes, or cameras, a table has whose curves are all in the file. */
static uint32_t CountNodes(const capgras::ByteRange& Bytes, const EmtHeader* Header, const EmtHeader::Nodes* Table, uint32_t PerNode,
                           uint32_t Needed) noexcept
{
    const EmtHeader::Length* const Length = Header->m_Length.Get();

    if (PerNode < Needed || !Bytes.Contains(Length, sizeof(*Length)) || !Bytes.Contains(Table, sizeof(*Table)) ||
        Length->m_FrameCount == 0 || !Bytes.ContainsArray(Table->m_Curves.Get(), uint64_t{ Table->m_Count } * PerNode))
    {
        return 0;
    }

    return Table->m_Count;
}

/** @brief A node has a length of its own from version 1.2 on; before, the file has one for all. In 0x1403D01F0 (read). */
static uint32_t GetFrameCountOf(const capgras::ByteRange& Bytes, const EmtHeader* Header, const EmtHeader::Nodes* Table,
                                uint32_t Node) noexcept
{
    static constexpr uint32_t kMajorBits = 8;
    static constexpr uint32_t kFirstWithOwnLengths = 0x102;

    const uint32_t Version = uint32_t{ Header->m_VersionMajor } << kMajorBits | Header->m_VersionMinor;
    const bool HasOwn = Version >= kFirstWithOwnLengths && Bytes.ContainsArray(Table->m_Lengths.Get(), Table->m_Count);

    return HasOwn ? Table->m_Lengths.Get()[Node].m_FrameCount : Header->m_Length.Get()->m_FrameCount;
}

bool EmtCurves::Set(const capgras::ByteRange& Bytes, const EmtHeader* Header, const EmtHeader::Nodes* Table, uint32_t PerNode, uint32_t Node,
                    uint32_t Needed)
{
    m_Curves.clear();
    m_FrameCount = 0;

    if (!IsAnimation(Bytes, Header) || Node >= CountNodes(Bytes, Header, Table, PerNode, Needed))
    {
        return false;
    }

    const uint32_t FrameCount = GetFrameCountOf(Bytes, Header, Table, Node);
    const auto* const Curves = Table->m_Curves.Get() + size_t{ Node } * PerNode;
    std::vector<const Curve*> Found;

    for (uint32_t Index = 0; Index < Needed; ++Index)
    {
        Found.push_back(Curves[Index].Get());

        if (FrameCount == 0 || !IsPlayable(Bytes, Found.back(), FrameCount))
        {
            return false;
        }
    }

    m_Curves = std::move(Found);
    m_FrameCount = FrameCount;

    return true;
}

uint32_t CEmtPlayer::GetNodeCount(const capgras::ByteRange& Bytes, const EmtHeader* Header) noexcept
{
    return IsAnimation(Bytes, Header) ? CountNodes(Bytes, Header, Header->m_Nodes.Get(), Header->m_CurvesPerNode, CurveIndex_Count) : 0;
}

uint32_t CEmtCameraPlayer::GetCameraCount(const capgras::ByteRange& Bytes, const EmtHeader* Header) noexcept
{
    return IsAnimation(Bytes, Header) ? CountNodes(Bytes, Header, Header->m_Cameras.Get(), Header->m_CurvesPerCamera, CurveIndex_Count) : 0;
}

const char* CEmtPlayer::GetNodeName(const capgras::ByteRange& Bytes, const EmtHeader* Header, uint32_t Node) noexcept
{
    const uint32_t Count = GetNodeCount(Bytes, Header);

    if (Node >= Count)
    {
        return "";
    }

    const EmtHeader::Names* const Names = Header->m_Nodes.Get()->m_Names.Get();

    if (!Bytes.Contains(Names, sizeof(*Names)) || !Bytes.ContainsArray(Names->m_Offsets.Get(), Count))
    {
        return "";
    }

    const char* const Text = Names->m_Text.Get() + Names->m_Offsets.Get()[Node];

    return Bytes.ContainsText(Text) ? Text : "";
}

CEmtPlayer::CEmtPlayer(const capgras::ByteRange& Bytes, const EmtHeader* Header, uint32_t Node) noexcept
{
    if (IsAnimation(Bytes, Header))
    {
        m_Curves.Set(Bytes, Header, Header->m_Nodes.Get(), Header->m_CurvesPerNode, Node, CurveIndex_Count);
    }
}

CEmtCameraPlayer::CEmtCameraPlayer(const capgras::ByteRange& Bytes, const EmtHeader* Header, uint32_t Camera)
{
    if (IsAnimation(Bytes, Header))
    {
        m_Curves.Set(Bytes, Header, Header->m_Cameras.Get(), Header->m_CurvesPerCamera, Camera, CurveIndex_Count);
    }
}

void EmtCurves::GetSamples(uint32_t Index, float Frame, float& Now, float& Next) const noexcept
{
    const Curve& Values = *m_Curves[Index];

    if ((Values.m_Flags & Curve::Constant) != 0)
    {
        memcpy(&Now, &Values.m_Values, sizeof(Now));
        Next = Now;

        return;
    }

    const uint32_t Last = m_FrameCount - 1;
    const uint32_t Whole = static_cast<uint32_t>(std::max(Frame, 0.0f));
    const uint32_t Sparse = Values.m_Flags & Curve::Sparse;
    const uint32_t First = Sparse != 0 ? FindPlace(Values.m_Keys.Get(), Sparse == Curve::SparseByte, Whole) : std::min(Whole, Last);

    // Nothing comes after the last frame. From a sample with a frame of its own it goes on as if the next one had the next frame.
    bool bHolds = Whole >= Last || First + 1 >= *Values.m_Values.Get();

    if (const uint32_t Jumps = Values.m_Flags & Curve::Jumps; Jumps != 0)
    {
        const uint32_t* const Table = Values.m_Jumps.Get();
        const bool bBytes = Jumps == Curve::JumpsByte;
        bHolds = bHolds || ReadNumber(Table, bBytes, FindPlace(Table, bBytes, First)) == First;
    }

    Now = ReadSample(Values, First);
    Next = bHolds ? Now : ReadSample(Values, First + 1);
}

/** @brief How far a time is behind its frame. */
static float GetFraction(float Frame) noexcept
{
    return Frame - static_cast<float>(static_cast<int>(Frame));
}

float EmtCurves::GetValue(uint32_t Index, float Frame) const noexcept
{
    float Now = 0.0f;
    float Next = 0.0f;
    GetSamples(Index, Frame, Now, Next);

    return Now + (Next - Now) * GetFraction(Frame);
}

K_MATH::CVector EmtCurves::GetVector(uint32_t First, float Frame) const noexcept
{
    return { GetValue(First, Frame), GetValue(First + 1, Frame), GetValue(First + 2, Frame) };
}

K_MATH::CQuaternion EmtCurves::GetRotation(uint32_t First, float Frame) const noexcept
{
    K_MATH::CVector Now;
    K_MATH::CVector Next;
    GetSamples(First, Frame, Now.m_X, Next.m_X);
    GetSamples(First + 1, Frame, Now.m_Y, Next.m_Y);
    GetSamples(First + 2, Frame, Now.m_Z, Next.m_Z);

    return K_MATH::Slerp(K_MATH::MakeRotation(Now), K_MATH::MakeRotation(Next), GetFraction(Frame));
}

bool CEmtPlayer::GetMatrix(float Frame, K_MATH::CMatrix& Result) const noexcept
{
    if (m_Curves.GetFrameCount() == 0 || m_Curves.GetValue(CurveIndex_Visibility, Frame) < kVisible)
    {
        return false;
    }

    Result = K_MATH::MakeTransform(m_Curves.GetVector(CurveIndex_Position, Frame), m_Curves.GetRotation(CurveIndex_Rotation, Frame), 1.0f);

    return true;
}

CEmtCameraPlayer::View CEmtCameraPlayer::GetView(float Seconds) const noexcept
{
    if (!IsReady())
    {
        return {};
    }

    const float Frame = Seconds * kFramesPerSecond;
    const K_MATH::CQuaternion Rotation = m_Curves.GetRotation(CurveIndex_Rotation, Frame);

    return { K_MATH::MakeTransform(m_Curves.GetVector(CurveIndex_Position, Frame), Rotation, 1.0f),
             m_Curves.GetValue(CurveIndex_FieldOfView, Frame) };
}

CEmtLightPlayer::CEmtLightPlayer(const capgras::ByteRange& Bytes, const EmtHeader* Header, uint32_t Light)
{
    const auto* const pHeader = static_cast<const EmtLightHeader*>(Header);

    // Where the length begins right behind the smaller start there is no table of lights.
    if (IsAnimation(Bytes, Header) && Bytes.Contains(pHeader, sizeof(*pHeader)) &&
        reinterpret_cast<const uint8_t*>(Header->m_Length.Get()) >= reinterpret_cast<const uint8_t*>(pHeader + 1))
    {
        m_Curves.Set(Bytes, Header, pHeader->m_Lights.Get(), pHeader->m_CurvesPerLight, Light, CurveIndex_Count);
    }
}

CEmtLightPlayer::Light CEmtLightPlayer::GetLight(float Frame) const noexcept
{
    if (!IsReady())
    {
        return {};
    }

    const K_MATH::CVector Color = m_Curves.GetVector(CurveIndex_Color, Frame);
    const K_MATH::CVector Position = m_Curves.GetVector(CurveIndex_Position, Frame);

    return { .m_Matrix = K_MATH::MakeTransform(Position, m_Curves.GetRotation(CurveIndex_Rotation, Frame), 1.0f),
             .m_Color = { Color.m_X, Color.m_Y, Color.m_Z },
             .m_Range = m_Curves.GetValue(CurveIndex_Range, Frame),
             .m_Intensity = m_Curves.GetValue(CurveIndex_Intensity, Frame),
             .m_InnerAngle = m_Curves.GetValue(CurveIndex_InnerAngle, Frame),
             .m_Softness = m_Curves.GetValue(CurveIndex_Softness, Frame) };
}

} // namespace tp::effect_lib
