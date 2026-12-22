#include "libtp/effect_lib/EmtPlayer.h"

#include <algorithm>
#include <cstring>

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

uint32_t CEmtPlayer::GetNodeCount(const capgras::ByteRange& Bytes, const EmtHeader* Header) noexcept
{
    if (!Bytes.Contains(Header, sizeof(EmtHeader)) || memcmp(Header->m_Magic, kMagic, sizeof(kMagic)) != 0)
    {
        return 0;
    }

    const EmtHeader::Length* const Length = Header->m_Length.Get();
    const EmtHeader::Nodes* const Nodes = Header->m_Nodes.Get();

    if (Header->m_CurvesPerNode < CurveIndex_Count || !Bytes.Contains(Length, sizeof(*Length)) || !Bytes.Contains(Nodes, sizeof(*Nodes)) ||
        Length->m_FrameCount == 0 || !Bytes.ContainsArray(Nodes->m_Curves.Get(), uint64_t{ Nodes->m_Count } * Header->m_CurvesPerNode))
    {
        return 0;
    }

    return Nodes->m_Count;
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
    if (Node >= GetNodeCount(Bytes, Header))
    {
        return;
    }

    const EmtHeader::Length* const Length = Header->m_Length.Get();
    const auto* const Curves = Header->m_Nodes.Get()->m_Curves.Get() + size_t{ Node } * Header->m_CurvesPerNode;
    const Curve* Found[CurveIndex_Count] = {};

    for (int Index = 0; Index < CurveIndex_Count; ++Index)
    {
        Found[Index] = Curves[Index].Get();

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

    Result = K_MATH::MakeTransform(GetVector(CurveIndex_Position), Rotation, 1.0f);

    return true;
}

} // namespace tp::effect_lib
