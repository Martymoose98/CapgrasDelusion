#include "game/MotionLoan.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <optional>

#include "libtp/math/KMath.h"
#include "libtp/res/Kpk.h"

using tp::K_MATH::CQuaternion;
using tp::K_MATH::CVector;
using tp::mot::Cmf;
using tp::mot::CmfHeader;
using tp::mot::Engine;

static constexpr uint8_t kVersion = 2;       // the tracks go by the numbers of the bones
static constexpr int32_t kFrameStep = 2;     // from one value to the next
static constexpr float kOne = 32767.0f;      // stands for 1 in a rotation
static constexpr uint8_t kKindOfMotions = 0x7F;

/** @brief Bytes that grow, with places of four. */
class Writer
{
public:
    template <typename T>
    size_t Add(const T& Value)
    {
        const size_t Place = m_Bytes.size();
        const auto* const pBytes = reinterpret_cast<const uint8_t*>(&Value);
        m_Bytes.insert(m_Bytes.end(), pBytes, pBytes + sizeof(T));

        return Place;
    }

    template <typename T>
    void Set(size_t Place, const T& Value)
    {
        memcpy(m_Bytes.data() + Place, &Value, sizeof(T));
    }

    size_t AddZeros(size_t Count)
    {
        const size_t Place = m_Bytes.size();
        m_Bytes.resize(Place + Count);

        return Place;
    }

    /** @brief A number of frames and the frames, filled up to whole pairs. */
    void AddFrames(const std::vector<uint16_t>& Frames)
    {
        Add(static_cast<uint16_t>(Frames.size()));

        for (const uint16_t Frame : Frames)
        {
            Add(Frame);
        }

        if (Frames.size() % 2 == 0)
        {
            Add(uint16_t{ 0 });
        }
    }

    size_t GetSize(void) const noexcept { return m_Bytes.size(); }
    std::vector<uint8_t>& GetBytes(void) noexcept { return m_Bytes; }

private:
    std::vector<uint8_t> m_Bytes;
};

static CQuaternion Conjugate(const CQuaternion& Value) noexcept { return { -Value.m_X, -Value.m_Y, -Value.m_Z, Value.m_W }; }

static std::optional<CQuaternion> GetRotation(const Cmf& Motion, int32_t Track, float Frame) noexcept
{
    CQuaternion Result;

    return Track != Cmf::kNoTrack && Motion.GetRotation(Track, Frame, Engine::Older, Result) ? std::optional(Result) : std::nullopt;
}

static std::optional<CVector> GetPosition(const Cmf& Motion, int32_t Track, float Frame) noexcept
{
    CVector Result;

    return Track != Cmf::kNoTrack && Motion.GetPosition(Track, Frame, Result) ? std::optional(Result) : std::nullopt;
}

static void AddRotation(Writer& File, const CQuaternion& Value)
{
    const float Length = std::sqrt(Dot(Value, Value));

    for (const float Part : { Value.m_X, Value.m_Y, Value.m_Z, Value.m_W })
    {
        File.Add(static_cast<int16_t>(std::lround(std::clamp(Part / Length, -1.0f, 1.0f) * kOne)));
    }
}

static std::vector<uint8_t> Pack(const std::vector<uint8_t>& Motion)
{
    Writer File;
    File.Add(tp::res::KpkHeader{ { 'K', 'P' }, tp::res::KpkHeader::kNarrow, kKindOfMotions, 1, 0 });
    const size_t Offset = File.Add(uint32_t{ 0 });
    File.Add(static_cast<uint32_t>(Motion.size()));
    File.Add(uint32_t{ 0 }); // no names
    File.Set(Offset, static_cast<uint32_t>(File.GetSize()));
    File.GetBytes().insert(File.GetBytes().end(), Motion.begin(), Motion.end());

    return std::move(File.GetBytes());
}

std::vector<uint8_t> LendMotion(const Cmf& Motion, const MotionSide& Lender, const MotionSide& Borrower, const char* Name)
{
    static constexpr float kLeastDot = 0.866f; // the cosine of half of 60 degrees: whose bone points further away has other axes

    const int32_t BoneCount = Borrower.m_Skeleton.GetBoneCount();

    if (!Motion.IsValid() || !Lender.m_Stay.IsValid() || !Borrower.m_Stay.IsValid() || BoneCount <= 0 || Motion.GetFrameCount() < 1)
    {
        return {};
    }

    // Who is taller goes further: the hips, the highest of what a stand puts somewhere, say how much.
    int32_t Hips = 0;
    float OwnHeight = 0.0f;

    for (int32_t Bone = 0; Bone < BoneCount; ++Bone)
    {
        const std::optional<CVector> Place =
            GetPosition(Borrower.m_Stay, Borrower.m_Stay.FindTrack(Bone, Borrower.m_Skeleton.GetBoneName(Bone)), 0.0f);

        if (Place && Place->m_Y > OwnHeight)
        {
            Hips = Bone;
            OwnHeight = Place->m_Y;
        }
    }

    const int32_t OtherHips = Lender.m_Skeleton.FindBone(Borrower.m_Skeleton.GetBoneName(Hips));
    const std::optional<CVector> OtherPlace =
        OtherHips >= 0 ? GetPosition(Lender.m_Stay, Lender.m_Stay.FindTrack(OtherHips, Borrower.m_Skeleton.GetBoneName(Hips)), 0.0f) : std::nullopt;
    const float Size = OtherPlace && OtherPlace->m_Y > 0.0f ? OwnHeight / OtherPlace->m_Y : 1.0f;

    std::vector<uint16_t> Frames;

    for (int32_t Frame = 0; Frame < Motion.GetFrameCount() - 1; Frame += kFrameStep)
    {
        Frames.push_back(static_cast<uint16_t>(Frame));
    }

    Frames.push_back(static_cast<uint16_t>(Motion.GetFrameCount() - 1));

    CmfHeader Header = {};
    memcpy(Header.m_Magic, "CMF", sizeof(Header.m_Magic));
    Header.m_Version = kVersion;
    Header.m_FrameCount = static_cast<uint16_t>(Motion.GetFrameCount());
    Header.m_BoneCount = static_cast<uint16_t>(BoneCount);
    strncpy_s(Header.m_Name, Name, _TRUNCATE);
    std::fill(std::begin(Header.m_MovedBones), std::end(Header.m_MovedBones), uint8_t{ 0xFF });
    Header.m_StartRotation[3] = 1.0f;
    std::fill(std::begin(Header.m_Unknown88), std::end(Header.m_Unknown88), 1.0f);

    Writer File;
    File.Add(Header);
    Header.m_Rotations = static_cast<uint32_t>(File.AddZeros(sizeof(uint32_t) * BoneCount));
    Header.m_Positions = static_cast<uint32_t>(File.AddZeros(sizeof(uint32_t) * BoneCount));
    File.Set(0, Header);

    for (int32_t Bone = 0; Bone < BoneCount; ++Bone)
    {
        const char* const pBone = Borrower.m_Skeleton.GetBoneName(Bone);
        const int32_t Other = Lender.m_Skeleton.FindBone(pBone);
        const int32_t OwnTrack = Borrower.m_Stay.FindTrack(Bone, pBone);
        const int32_t OtherStay = Other >= 0 ? Lender.m_Stay.FindTrack(Other, pBone) : Cmf::kNoTrack;
        const int32_t OtherTrack = Other >= 0 ? Motion.FindTrack(Other, pBone) : Cmf::kNoTrack;

        if (const std::optional<CQuaternion> Own = GetRotation(Borrower.m_Stay, OwnTrack, 0.0f))
        {
            const std::optional<CQuaternion> Before = GetRotation(Lender.m_Stay, OtherStay, 0.0f);
            const bool Fits = Before && GetRotation(Motion, OtherTrack, 0.0f) && std::fabs(Dot(*Own, *Before)) >= kLeastDot;

            File.Set(Header.m_Rotations + sizeof(uint32_t) * Bone, static_cast<uint32_t>(File.GetSize() - Header.m_Rotations));
            File.AddFrames(Frames);
            CQuaternion Last = *Own;

            for (const uint16_t Frame : Frames)
            {
                CQuaternion Next = Fits ? *Own * (Conjugate(*Before) * *GetRotation(Motion, OtherTrack, Frame)) : *Own;

                // The short way from one value to the next.
                if (Dot(Next, Last) < 0.0f)
                {
                    Next = { -Next.m_X, -Next.m_Y, -Next.m_Z, -Next.m_W };
                }

                AddRotation(File, Next);
                Last = Next;
            }
        }

        // Of the places only the whole and the hips follow the lender.
        if (const std::optional<CVector> Own = GetPosition(Borrower.m_Stay, OwnTrack, 0.0f))
        {
            const std::optional<CVector> Before = GetPosition(Lender.m_Stay, OtherStay, 0.0f);
            const bool Fits = (Bone == 0 || Bone == Hips) && Before && GetPosition(Motion, OtherTrack, 0.0f);

            File.Set(Header.m_Positions + sizeof(uint32_t) * Bone, static_cast<uint32_t>(File.GetSize() - Header.m_Positions));
            File.AddFrames(Frames);

            for (const uint16_t Frame : Frames)
            {
                const CVector Next = Fits ? *Own + (*GetPosition(Motion, OtherTrack, Frame) - *Before) * Size : *Own;
                File.Add(Next.m_X);
                File.Add(Next.m_Y);
                File.Add(Next.m_Z);
            }
        }
    }

    return Pack(File.GetBytes());
}
