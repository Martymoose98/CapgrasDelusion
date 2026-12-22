#include "libtp/mot/Cmf.h"

#include <algorithm>
#include <cstring>

#include "capgras/ByteRange.h"

namespace tp::mot
{

static constexpr char kMagic[3] = { 'C', 'M', 'F' };
static constexpr float kSmallestPart = 0.001f; // 0x1408435F0: nearer than this to a stored value it is that value

// The whole number that stands for 1 in a rotation. The two managers do not agree.
static constexpr float kLibtpOne = 32767.0f; // 0x140CE8F40
static constexpr float kOlderOne = 32768.0f; // 0x140BA2E30

static constexpr int32_t kBitsPerByte = 8;
static constexpr size_t kValuesPerRotation = 4;
static constexpr size_t kValuesPerVector = 3;

static const uint32_t* GetNamesOffset(const CmfHeader* Header) noexcept
{
    return reinterpret_cast<const uint32_t*>(Header + 1);
}

Cmf::Cmf(std::span<const uint8_t> File) noexcept
{
    const auto* Header = reinterpret_cast<const CmfHeader*>(File.data());

    if (File.size() < sizeof(CmfHeader) || memcmp(Header->m_Magic, kMagic, sizeof(kMagic)) != 0)
    {
        return;
    }

    const capgras::ByteRange Bytes(File.data(), File.size());

    if (!Bytes.ContainsText(Header->m_Name))
    {
        return;
    }

    if (Header->m_Version >= CmfHeader::kFirstVersionWithNames)
    {
        const uint32_t* Offset = GetNamesOffset(Header);

        if (!Bytes.ContainsArray(Offset, 1) ||
            !Bytes.Contains(File.data() + *Offset, uint64_t{ CmfHeader::kBoneNameSize } * Header->m_BoneCount))
        {
            return;
        }
    }

    m_pHeader = Header;

    if (!HasWholeTracks(File.size(), Header->m_Rotations, sizeof(int16_t) * kValuesPerRotation) ||
        !HasWholeTracks(File.size(), Header->m_Positions, sizeof(float) * kValuesPerVector) ||
        !HasWholeTracks(File.size(), Header->m_Scales, sizeof(float) * kValuesPerVector))
    {
        m_pHeader = nullptr;
        return;
    }

    for (int32_t Index = 0; Index < GetTrackCount() && !m_bHasScales; ++Index)
    {
        m_bHasScales = GetTrack(Header->m_Scales, Index).m_Count > 0;
    }
}

bool Cmf::HasWholeTracks(size_t FileSize, uint32_t Table, size_t ValueSize) const noexcept
{
    const capgras::ByteRange Bytes(m_pHeader, FileSize);
    const auto* Offsets = reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(m_pHeader) + Table);

    if (Table == 0)
    {
        return true;
    }

    if (!Bytes.ContainsArray(Offsets, m_pHeader->m_BoneCount))
    {
        return false;
    }

    for (int32_t Index = 0; Index < GetTrackCount(); ++Index)
    {
        const auto* Count = reinterpret_cast<const uint16_t*>(reinterpret_cast<const uint8_t*>(Offsets) + Offsets[Index]);

        if (Offsets[Index] == 0)
        {
            continue;
        }

        if (!Bytes.ContainsArray(Count, 1))
        {
            return false;
        }

        const Track Found = GetTrack(Table, Index);

        if (!Bytes.ContainsArray(Found.m_pFrames, *Count) || !Bytes.Contains(Found.m_pValues, uint64_t{ ValueSize } * *Count))
        {
            return false;
        }
    }

    return true;
}

Cmf::Track Cmf::GetTrack(uint32_t Table, int32_t Index) const noexcept
{
    if (Table == 0 || Index < 0 || Index >= GetTrackCount())
    {
        return {};
    }

    const uint8_t* Start = reinterpret_cast<const uint8_t*>(m_pHeader) + Table;
    const uint32_t Offset = reinterpret_cast<const uint32_t*>(Start)[Index];

    if (Offset == 0)
    {
        return {};
    }

    // The count and the frames together fill whole pairs of numbers, so that the values begin on four bytes.
    const auto* Numbers = reinterpret_cast<const uint16_t*>(Start + Offset);
    const int32_t Count = *Numbers;
    const int32_t Filled = (Count + 2) & ~1;

    return { Numbers + 1, reinterpret_cast<const uint8_t*>(Numbers + Filled), Count };
}

bool Cmf::Moves(int32_t Bone) const noexcept
{
    if (m_pHeader == nullptr || Bone < 0 || static_cast<size_t>(Bone) >= sizeof(m_pHeader->m_MovedBones) * kBitsPerByte)
    {
        return false;
    }

    return (m_pHeader->m_MovedBones[Bone / kBitsPerByte] >> (Bone % kBitsPerByte) & 1) != 0;
}

const char* Cmf::GetTrackName(int32_t Track) const noexcept
{
    if (Track < 0 || Track >= GetTrackCount() || m_pHeader->m_Version < CmfHeader::kFirstVersionWithNames)
    {
        return nullptr;
    }

    return reinterpret_cast<const char*>(m_pHeader) + *GetNamesOffset(m_pHeader) + size_t{ CmfHeader::kBoneNameSize } * Track;
}

int32_t Cmf::FindTrack(int32_t Bone, const char* BoneName) const noexcept
{
    if (GetTrackName(0) == nullptr)
    {
        return Bone;
    }

    // Ours: most motions have the bones in the order of the skeleton.
    if (Bone < GetTrackCount() && strncmp(GetTrackName(Bone), BoneName, CmfHeader::kBoneNameSize) == 0)
    {
        return Bone;
    }

    for (int32_t Index = 0; Index < GetTrackCount(); ++Index)
    {
        if (strncmp(GetTrackName(Index), BoneName, CmfHeader::kBoneNameSize) == 0)
        {
            return Index;
        }
    }

    return kNoTrack;
}

/**
 * @brief The last value at or before a frame, and how much of the way to the next one has passed. 0x1408431E0 and 0x1404038E0 (read), which
 * look for it from a guess on; the frames rise, so the result is the same.
 */
int32_t Cmf::FindKey(const Track& Source, float Frame, float& Passed) const noexcept
{
    const uint16_t* End = Source.m_pFrames + Source.m_Count;
    const uint16_t* After = std::upper_bound(Source.m_pFrames, End, static_cast<int32_t>(Frame));
    const int32_t Key = std::max(static_cast<int32_t>(After - Source.m_pFrames) - 1, 0);
    const float KeyFrame = Source.m_pFrames[Key];

    Passed = 0.0f;

    if (Key + 1 < Source.m_Count && KeyFrame < static_cast<float>(GetFrameCount() - 1))
    {
        Passed = (Frame - KeyFrame) / (static_cast<float>(Source.m_pFrames[Key + 1]) - KeyFrame);
    }

    return Key;
}

static K_MATH::CQuaternion ReadRotation(const uint8_t* Values, int32_t Key, Engine Reader) noexcept
{
    const auto* Numbers = reinterpret_cast<const int16_t*>(Values) + kValuesPerRotation * Key;
    const float Factor = 1.0f / (Reader == Engine::Older ? kOlderOne : kLibtpOne);

    return { Numbers[0] * Factor, Numbers[1] * Factor, Numbers[2] * Factor, Numbers[3] * Factor };
}

bool Cmf::GetRotation(int32_t Track, float Frame, Engine Reader, K_MATH::CQuaternion& Result) const noexcept
{
    const Cmf::Track Source = m_pHeader != nullptr ? GetTrack(m_pHeader->m_Rotations, Track) : Cmf::Track();

    if (Source.m_Count == 0)
    {
        return false;
    }

    float Passed;
    const int32_t Key = FindKey(Source, Frame, Passed);

    // A value that is met exactly keeps the length it has in the file.
    Result = ReadRotation(Source.m_pValues, Key, Reader);

    // libtp's code begins at that part of the way, the older just behind it. A step of 0.18 frames in a track of 180 meets it exactly.
    if (Passed > kSmallestPart || (Passed == kSmallestPart && Reader == Engine::Libtp))
    {
        Result = K_MATH::Nlerp(Result, ReadRotation(Source.m_pValues, Key + 1, Reader), Passed);
    }

    return true;
}

bool Cmf::GetVector(uint32_t Table, int32_t Index, float Frame, K_MATH::CVector& Result) const noexcept
{
    const Track Source = GetTrack(Table, Index);

    if (Source.m_Count == 0)
    {
        return false;
    }

    float Passed;
    const int32_t Key = FindKey(Source, Frame, Passed);
    const auto* Values = reinterpret_cast<const K_MATH::CVector*>(Source.m_pValues) + Key;

    Result = Passed > kSmallestPart ? K_MATH::Lerp(Values[0], Values[1], Passed) : Values[0];

    return true;
}

bool Cmf::GetPosition(int32_t Track, float Frame, K_MATH::CVector& Result) const noexcept
{
    return m_pHeader != nullptr && GetVector(m_pHeader->m_Positions, Track, Frame, Result);
}

bool Cmf::GetScale(int32_t Track, float Frame, K_MATH::CVector& Result) const noexcept
{
    return m_pHeader != nullptr && GetVector(m_pHeader->m_Scales, Track, Frame, Result);
}

K_MATH::CMatrix Cmf::GetRoot(float Frame, Engine Reader) const noexcept
{
    K_MATH::CQuaternion Rotation;
    K_MATH::CVector Position;
    GetRotation(0, Frame, Reader, Rotation);
    GetPosition(0, Frame, Position);

    return K_MATH::MakeTransform(Position, Rotation, 1.0f);
}

K_MATH::CMatrix Cmf::GetStartMatrix(void) const noexcept
{
    if (m_pHeader == nullptr)
    {
        return {};
    }

    const float* const Turn = m_pHeader->m_StartRotation;
    const float* const Place = m_pHeader->m_StartPosition;

    return K_MATH::MakeTransform({ Place[0], Place[1], Place[2] }, K_MATH::CQuaternion{ Turn[0], Turn[1], Turn[2], Turn[3] }, 1.0f);
}

} // namespace tp::mot
