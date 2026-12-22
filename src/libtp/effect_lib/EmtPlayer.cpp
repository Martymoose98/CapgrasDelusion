#include "libtp/effect_lib/EmtPlayer.h"

#include <algorithm>
#include <cstring>

#include "capgras/Log.h"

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

/** @brief Whether a curve lies inside the file and is of a kind that ours can play. */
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

    if ((Values->m_Flags & (Curve::Sparse | Curve::Jumps)) != 0)
    {
        capgras::NotBuilt(0x1403CE290, "EMT curves with a table of keys; the title has none");
        return false;
    }

    const uint32_t SampleSize = GetSampleSize(*Values);
    const uint32_t* Count = Values->m_Values.Get();

    return SampleSize != 0 && Bytes.Contains(Count, sizeof(uint32_t)) && *Count >= FrameCount &&
           Bytes.Contains(Count, sizeof(uint32_t) + uint64_t{ *Count } * SampleSize);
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

uint32_t CEmtPlayer::GetNodeCount(const capgras::ByteRange& Bytes, const EmtHeader* Header) noexcept
{
    if (!Bytes.Contains(Header, sizeof(EmtHeader)) || memcmp(Header->m_Magic, kMagic, sizeof(kMagic)) != 0)
    {
        return 0;
    }

    const EmtHeader::Nodes* const Nodes = Header->m_Nodes.Get();

    return Bytes.Contains(Nodes, sizeof(*Nodes)) ? Nodes->m_Count : 0;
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
    const uint32_t NodeCount = GetNodeCount(Bytes, Header);

    if (Node >= NodeCount)
    {
        return;
    }

    const EmtHeader::Length* Length = Header->m_Length.Get();
    const EmtHeader::Nodes* Nodes = Header->m_Nodes.Get();
    const uint32_t CurvesPerNode = Header->m_CurvesPerNode;

    if (CurvesPerNode != CurveIndex_Count || !Bytes.Contains(Length, sizeof(*Length)) || Length->m_FrameCount == 0 ||
        !Bytes.ContainsArray(Nodes->m_Curves.Get(), (Node + 1) * CurvesPerNode))
    {
        return;
    }

    const Curve* Found[CurveIndex_Count] = {};

    for (int Index = 0; Index < CurveIndex_Count; ++Index)
    {
        Found[Index] = Nodes->m_Curves.Get()[Node * CurvesPerNode + Index].Get();

        if (!IsPlayable(Bytes, Found[Index], Length->m_FrameCount))
        {
            return;
        }
    }

    std::copy(std::begin(Found), std::end(Found), std::begin(m_pCurves));
    m_FrameCount = Length->m_FrameCount;
}

/** @brief The samples on both sides of a time. 0x1408CBE00 (read). */
void CEmtPlayer::GetSamples(int Index, float Frame, float& Now, float& Next) const noexcept
{
    const Curve& Values = *m_pCurves[Index];

    if ((Values.m_Flags & Curve::Constant) != 0)
    {
        memcpy(&Now, &Values.m_Values, sizeof(Now));
        Next = Now;

        return;
    }

    const uint32_t Last = m_FrameCount - 1;
    const uint32_t First = std::min(static_cast<uint32_t>(std::max(Frame, 0.0f)), Last);

    // Nothing comes after the last frame.
    Now = ReadSample(Values, First);
    Next = First < Last ? ReadSample(Values, First + 1) : Now;
}

float CEmtPlayer::GetValue(int Index, float Frame) const noexcept
{
    float Now = 0.0f;
    float Next = 0.0f;
    GetSamples(Index, Frame, Now, Next);

    return Now + (Next - Now) * (Frame - static_cast<float>(static_cast<int>(Frame)));
}

bool CEmtPlayer::GetMatrix(float Frame, K_MATH::CMatrix& Result) const noexcept
{
    if (m_FrameCount == 0 || GetValue(CurveIndex_Visibility, Frame) < kVisible)
    {
        return false;
    }

    const auto GetVector = [this, Frame](int Index) -> K_MATH::CVector
    { return { GetValue(Index, Frame), GetValue(Index + 1, Frame), GetValue(Index + 2, Frame) }; };

    K_MATH::CVector Now;
    K_MATH::CVector Next;
    GetSamples(CurveIndex_Rotation, Frame, Now.m_X, Next.m_X);
    GetSamples(CurveIndex_Rotation + 1, Frame, Now.m_Y, Next.m_Y);
    GetSamples(CurveIndex_Rotation + 2, Frame, Now.m_Z, Next.m_Z);

    const float Passed = Frame - static_cast<float>(static_cast<int>(Frame));
    const K_MATH::CQuaternion Rotation = K_MATH::Slerp(K_MATH::MakeRotation(Now), K_MATH::MakeRotation(Next), Passed);

    const K_MATH::CVector Scale = GetVector(CurveIndex_Scale);
    Result = K_MATH::MakeTransform(GetVector(CurveIndex_Position), Rotation, 1.0f);
    Result.SetColumn(0, Result.GetColumn(0) * Scale.m_X);
    Result.SetColumn(1, Result.GetColumn(1) * Scale.m_Y);
    Result.SetColumn(2, Result.GetColumn(2) * Scale.m_Z);

    return true;
}

} // namespace tp::effect_lib
