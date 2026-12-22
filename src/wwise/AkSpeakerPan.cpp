#include "wwise/AkSpeakerPan.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>
#include <vector>

static constexpr float kHalfPower = std::numbers::sqrt2_v<float> / 2.0f; // -3 dB

// ---- Speakers --------------------------------------------------------------------------------------------------------------------

uint32_t AkGetSpeakers(uint32_t ChannelCount) noexcept
{
    static constexpr uint32_t kSurroundCount = 6;

    switch (ChannelCount)
    {
    case 1:
        return AkSpeakers_Mono;
    case 2:
        return AkSpeakers_Stereo;
    case kSurroundCount:
        return AkSpeakers_5_1;
    case kAkMaxChannels:
        return AkSpeakers_7_1;
    default:
        return 0;
    }
}

/** @brief Where the sound of a speaker goes when the output has not got it. */
struct SpeakerNeighbours
{
    uint32_t m_Speaker;
    uint32_t m_Beside;   // takes it as it is
    uint32_t m_Front[2]; // else these, at -3 dB
};

/** @brief The deepest tones are left out where there is no speaker for them. */
static constexpr SpeakerNeighbours kNeighbours[] = {
    { AkSpeaker_FrontCenter, 0, { AkSpeaker_FrontLeft, AkSpeaker_FrontRight } },
    { AkSpeaker_BackLeft, AkSpeaker_SideLeft, { AkSpeaker_FrontLeft } },
    { AkSpeaker_BackRight, AkSpeaker_SideRight, { AkSpeaker_FrontRight } },
    { AkSpeaker_SideLeft, 0, { AkSpeaker_FrontLeft } },
    { AkSpeaker_SideRight, 0, { AkSpeaker_FrontRight } },
};

uint32_t AkGetChannel(uint32_t Speakers, uint32_t Speaker) noexcept
{
    return static_cast<uint32_t>(std::popcount(Speakers & (Speaker - 1)));
}

AkMixMatrix AkGetMixMatrix(uint32_t InputSpeakers, uint32_t OutputSpeakers, float Center) noexcept
{
    AkMixMatrix Matrix;
    Matrix.m_InputCount = static_cast<uint32_t>(std::popcount(InputSpeakers));
    Matrix.m_OutputCount = static_cast<uint32_t>(std::popcount(OutputSpeakers));

    if (Matrix.m_InputCount > kAkMaxChannels || Matrix.m_OutputCount > kAkMaxChannels)
    {
        return {};
    }

    if (InputSpeakers == AkSpeakers_Mono && (OutputSpeakers & AkSpeakers_Stereo) == AkSpeakers_Stereo)
    {
        const bool HasCenter = (OutputSpeakers & AkSpeaker_FrontCenter) != 0;
        const float Side = HasCenter ? std::sqrt((1.0f - Center) * 0.5f) : kHalfPower;

        Matrix.m_Gains[0][AkGetChannel(OutputSpeakers, AkSpeaker_FrontLeft)] = Side;
        Matrix.m_Gains[0][AkGetChannel(OutputSpeakers, AkSpeaker_FrontRight)] = Side;

        if (HasCenter)
        {
            Matrix.m_Gains[0][AkGetChannel(OutputSpeakers, AkSpeaker_FrontCenter)] = std::sqrt(Center);
        }

        return Matrix;
    }

    for (uint32_t Left = InputSpeakers; Left != 0; Left &= Left - 1)
    {
        const uint32_t Speaker = Left & (0 - Left);
        float* Gains = Matrix.m_Gains[AkGetChannel(InputSpeakers, Speaker)];

        if ((OutputSpeakers & Speaker) != 0)
        {
            Gains[AkGetChannel(OutputSpeakers, Speaker)] = 1.0f;
            continue;
        }

        const auto IsIt = [Speaker](const SpeakerNeighbours& Entry) { return Entry.m_Speaker == Speaker; };
        const auto Found = std::find_if(std::begin(kNeighbours), std::end(kNeighbours), IsIt);

        if (Found == std::end(kNeighbours))
        {
            continue;
        }

        if ((OutputSpeakers & Found->m_Beside) != 0)
        {
            Gains[AkGetChannel(OutputSpeakers, Found->m_Beside)] = 1.0f;
            continue;
        }

        for (const uint32_t Neighbour : Found->m_Front)
        {
            if ((OutputSpeakers & Neighbour) != 0)
            {
                Gains[AkGetChannel(OutputSpeakers, Neighbour)] = kHalfPower;
            }
        }
    }

    return Matrix;
}

AkMixMatrix AkBlend(const AkMixMatrix& First, const AkMixMatrix& Second, float Share) noexcept
{
    AkMixMatrix Matrix = First;

    for (uint32_t From = 0; From < Matrix.m_InputCount; ++From)
    {
        for (uint32_t To = 0; To < Matrix.m_OutputCount; ++To)
        {
            Matrix.m_Gains[From][To] = First.m_Gains[From][To] * (1.0f - Share) + Second.m_Gains[From][To] * Share;
        }
    }

    return Matrix;
}

AkMixMatrix AkScale(const AkMixMatrix& Matrix, float Gain) noexcept
{
    AkMixMatrix Scaled = Matrix;

    for (auto& Row : Scaled.m_Gains)
    {
        for (float& Entry : Row)
        {
            Entry *= Gain;
        }
    }

    return Scaled;
}

void AkMixInto(float* Output, const float* Input, const AkMixMatrix& Last, const AkMixMatrix& Next, uint32_t FrameCount,
               uint32_t StepCount) noexcept
{
    const float FrameShare = 1.0f / static_cast<float>(std::max(StepCount, 1u));

    for (uint32_t From = 0; From < Next.m_InputCount; ++From)
    {
        for (uint32_t To = 0; To < Next.m_OutputCount; ++To)
        {
            const float Start = Last.m_Gains[From][To];
            const float Step = (Next.m_Gains[From][To] - Start) * FrameShare;

            for (uint32_t Frame = 0; Frame < FrameCount && (Start != 0.0f || Step != 0.0f); ++Frame)
            {
                const float Sample = Input[size_t{ Frame } * Next.m_InputCount + From];

                Output[size_t{ Frame } * Next.m_OutputCount + To] += Sample * (Start + Step * static_cast<float>(Frame));
            }
        }
    }
}

// ---- By hand ---------------------------------------------------------------------------------------------------------------------

/** @brief The powers of both sides and the middle for something that lies between left and right. */
struct SidePowers
{
    explicit SidePowers(const AkBalance& Balance) noexcept
    {
        const float ToEdge = std::min(Balance.m_Right, 1.0f - Balance.m_Right);

        m_Center = 2.0f * ToEdge * Balance.m_Center;
        m_Right = Balance.m_Right - ToEdge * Balance.m_Center;
        m_Left = 1.0f - m_Right - m_Center;
    }

    float m_Left;
    float m_Right;
    float m_Center;
};

/** @brief How much lies in front, at the sides and behind. */
struct DepthPowers
{
    DepthPowers(float Front, uint32_t OutputSpeakers) noexcept
    {
        static constexpr float kStep = 1.0f / 3.0f; // from one pair of speakers to the next, in four quarters

        const bool HasBack = (OutputSpeakers & AkSpeaker_BackLeft) != 0;
        const bool HasSide = (OutputSpeakers & AkSpeaker_SideLeft) != 0;

        if (HasBack && HasSide)
        {
            m_Front = std::max((4.0f * Front - 1.0f) * kStep, 0.0f);
            m_Back = std::max((3.0f - 4.0f * Front) * kStep, 0.0f);
            m_Side = 1.0f - (m_Front + m_Back);
        }
        else if (HasBack || HasSide)
        {
            m_Front = Front;
            (HasBack ? m_Back : m_Side) = 1.0f - Front;
        }
    }

    float m_Front = 1.0f;
    float m_Side = 0.0f;
    float m_Back = 0.0f;
};

AkMixMatrix AkGetBalanceMatrix(uint32_t InputSpeakers, uint32_t OutputSpeakers, const AkBalance& Balance) noexcept
{
    const bool IsMono = InputSpeakers == AkSpeakers_Mono;

    if ((!IsMono && InputSpeakers != AkSpeakers_Stereo) || (OutputSpeakers & AkSpeakers_Stereo) != AkSpeakers_Stereo)
    {
        return AkGetMixMatrix(InputSpeakers, OutputSpeakers, Balance.m_Center);
    }

    AkBalance Place = Balance;
    const bool HasCenter = IsMono && (OutputSpeakers & AkSpeaker_FrontCenter) != 0;
    Place.m_Center = HasCenter ? Balance.m_Center : 0.0f;

    const SidePowers FrontSides(Place);
    const DepthPowers Depths(Balance.m_Front, OutputSpeakers);
    const float Left = 1.0f - Balance.m_Right;

    struct Share
    {
        uint32_t m_Speaker;
        uint32_t m_InputChannel; // of two
        float m_Power;
    };

    const Share Shares[] = {
        { AkSpeaker_FrontLeft, 0, FrontSides.m_Left * Depths.m_Front },   { AkSpeaker_FrontRight, 1, FrontSides.m_Right * Depths.m_Front },
        { AkSpeaker_FrontCenter, 0, FrontSides.m_Center * Depths.m_Front }, { AkSpeaker_SideLeft, 0, Left * Depths.m_Side },
        { AkSpeaker_SideRight, 1, Balance.m_Right * Depths.m_Side },      { AkSpeaker_BackLeft, 0, Left * Depths.m_Back },
        { AkSpeaker_BackRight, 1, Balance.m_Right * Depths.m_Back },
    };

    AkMixMatrix Matrix;
    Matrix.m_InputCount = static_cast<uint32_t>(std::popcount(InputSpeakers));
    Matrix.m_OutputCount = static_cast<uint32_t>(std::popcount(OutputSpeakers));

    for (const Share& Entry : Shares)
    {
        if ((OutputSpeakers & Entry.m_Speaker) != 0)
        {
            const uint32_t From = IsMono ? 0 : Entry.m_InputChannel;
            Matrix.m_Gains[From][AkGetChannel(OutputSpeakers, Entry.m_Speaker)] = std::sqrt(std::max(Entry.m_Power, 0.0f));
        }
    }

    return Matrix;
}

// ---- In space --------------------------------------------------------------------------------------------------------------------

static constexpr float kDegreesToRadians = std::numbers::pi_v<float> / 180.0f;

/** @brief Three directions at right angles, one per row. */
using AkMatrix3 = std::array<AkVector, 3>;

/** @brief The angles of the speakers, to each side from the front, in degrees. The engine's defaults (0x14099FD30, read). */
static constexpr float kFrontAngle = 45.0f;
static constexpr float kSideAngle = 90.0f;
static constexpr float kBackAngle = 135.0f;
static constexpr float kOnlySurroundAngle = (kSideAngle + kBackAngle) / 2.0f; // where there is only one pair behind the front

/** @brief The smallest angle between two speakers decides how close the points of a cloud must lie (0x1409A39C0, read). */
static constexpr float kSmallestGap = 45.0f * kDegreesToRadians;

/** @brief One of the speakers around the listener, in their order from the back over the left. */
struct RingSpeaker
{
    float m_X;
    float m_Z;
    uint32_t m_Channel;
};

/** @brief The speakers around the listener. Two alone get two more behind, which are heard from the same side (0x14099DFA0, read). */
class SpeakerRing
{
public:
    SpeakerRing(uint32_t Speakers, bool HasCenter) noexcept
    {
        const bool HasSide = (Speakers & AkSpeaker_SideLeft) != 0;
        const bool HasBack = (Speakers & AkSpeaker_BackLeft) != 0;
        const float SideAngle = HasBack ? kSideAngle : kOnlySurroundAngle;
        const float BackAngle = HasSide ? kBackAngle : kOnlySurroundAngle;

        Add(HasBack, Speakers, AkSpeaker_BackLeft, -BackAngle);
        Add(HasSide, Speakers, AkSpeaker_SideLeft, -SideAngle);
        Add(!HasBack && !HasSide, Speakers, AkSpeaker_FrontLeft, -kBackAngle);
        Add(true, Speakers, AkSpeaker_FrontLeft, -kFrontAngle);
        Add(HasCenter, Speakers, AkSpeaker_FrontCenter, 0.0f);
        Add(true, Speakers, AkSpeaker_FrontRight, kFrontAngle);
        Add(!HasBack && !HasSide, Speakers, AkSpeaker_FrontRight, kBackAngle);
        Add(HasSide, Speakers, AkSpeaker_SideRight, SideAngle);
        Add(HasBack, Speakers, AkSpeaker_BackRight, BackAngle);
    }

    /** @brief The power of one point, shared by the two speakers it lies between. 0x14099CB10 (read). */
    void AddPoint(const AkVector& Place, float Power, float* Powers) const noexcept
    {
        static constexpr float kEpsilon = 0.00000011920929f; // so that nothing is divided by 0

        for (uint32_t Index = 0; Index < m_Count; ++Index)
        {
            const RingSpeaker& First = m_Speakers[Index];
            const RingSpeaker& Second = m_Speakers[(Index + 1) % m_Count];

            // Place as so much of the one and so much of the other.
            const float Scale = 1.0f / (First.m_X * Second.m_Z - First.m_Z * Second.m_X);
            const float OfFirst = (Place.m_X * Second.m_Z - Place.m_Z * Second.m_X) * Scale;
            const float OfSecond = (Place.m_Z * First.m_X - Place.m_X * First.m_Z) * Scale;
            const bool IsLast = Index + 1 == m_Count;

            if ((OfFirst >= 0.0f && OfSecond >= 0.0f) || IsLast)
            {
                const float FirstPower = (OfFirst + kEpsilon) * (OfFirst + kEpsilon);
                const float SecondPower = (OfSecond + kEpsilon) * (OfSecond + kEpsilon);
                const float Share = Power / (FirstPower + SecondPower);

                Powers[First.m_Channel] += Share * FirstPower;
                Powers[Second.m_Channel] += Share * SecondPower;
                return;
            }
        }
    }

private:
    void Add(bool IsThere, uint32_t Speakers, uint32_t Speaker, float Degrees) noexcept
    {
        if (IsThere)
        {
            const float Angle = Degrees * kDegreesToRadians;
            m_Speakers[m_Count++] = { std::sin(Angle), std::cos(Angle), AkGetChannel(Speakers, Speaker) };
        }
    }

    std::array<RingSpeaker, kAkMaxChannels> m_Speakers = {};
    uint32_t m_Count = 0;
};

/** @brief A share from 0 to 1 bent like half a wave, from -1/2 to 1/2: 0.04 to 0.96. Inlined, as in 0x1409A4BF0 (read). */
static float BendShare(float Centered) noexcept
{
    static constexpr float kCubic = 2.5838563f;

    return (std::numbers::pi_v<float> / 2.0f - Centered * Centered * kCubic) * Centered + 0.5f;
}

/** @brief How long X and Y of a direction become when its Z goes from one value to another. */
static float GetSideScale(float OldZ, float NewZ) noexcept
{
    static constexpr float kAlmostOne = 1.0001f;

    return std::sqrt((kAlmostOne - NewZ * NewZ) / (1.0f - OldZ * OldZ));
}

/** @brief Draws a direction towards +Z: Share 1 leaves it nearly where it is, 0 takes it there. */
static AkVector DrawToFront(const AkVector& Direction, float Share) noexcept
{
    static constexpr float kLargest = 0.9999f;

    const float Z = std::clamp(Direction.m_Z, -kLargest, kLargest);
    const float NewZ = (Z - 1.0f) * Share + 1.0f;
    const float SideScale = GetSideScale(Z, NewZ);

    return { Direction.m_X * SideScale, Direction.m_Y * SideScale, NewZ };
}

/** @brief The points that one channel is made of, around the front. 0x14099E9F0 (read). */
static std::vector<AkVector> MakeCloud(uint32_t ChannelCount, float Focus)
{
    static constexpr uint32_t kGroup = 4;
    static constexpr float kRounding = 1.01f;
    static constexpr float kPercent = 0.01f;

    const float HalfAngle = std::numbers::pi_v<float> / static_cast<float>(ChannelCount);
    const auto Needed = static_cast<uint32_t>(HalfAngle / kSmallestGap + kRounding);
    const uint32_t Count = (Needed + kGroup - 1) / kGroup * kGroup;
    const float Step = HalfAngle / static_cast<float>(Count);
    const float Share = BendShare(0.5f - Focus * kPercent);

    std::vector<AkVector> Cloud(Count);

    for (uint32_t Index = 0; Index < Count; ++Index)
    {
        const float Angle = (static_cast<float>(Count - 1) - 2.0f * static_cast<float>(Index)) * Step;
        Cloud[Index] = DrawToFront({ std::sin(Angle), 0.0f, std::cos(Angle) }, Share);
    }

    return Cloud;
}

/** @brief A turn that takes +Z to a direction, on the shortest way. The first half of 0x14099CC00 (read). */
static AkMatrix3 TurnFrontTo(const AkVector& Place) noexcept
{
    static constexpr float kEpsilon = 0.00000011920929f;

    const float LengthSquared = AkDot(Place, Place);

    if (LengthSquared <= 0.0f)
    {
        return { AkVector{ 1.0f, 0.0f, 0.0f }, AkVector{ 0.0f, 1.0f, 0.0f }, AkVector{ 0.0f, 0.0f, 1.0f } };
    }

    const AkVector Direction = AkScale(Place, 1.0f / std::sqrt(LengthSquared));
    const float X = Direction.m_X;
    const float Y = Direction.m_Y;
    const float Z = Direction.m_Z;
    const float SideSquared = X * X + Y * Y;

    if (SideSquared <= kEpsilon)
    {
        const float Sign = Z >= 0.0f ? 1.0f : -1.0f;

        return { AkVector{ 1.0f, 0.0f, 0.0f }, AkVector{ 0.0f, Sign, 0.0f }, AkVector{ 0.0f, 0.0f, Sign } };
    }

    const float SideScale = 1.0f / std::sqrt(SideSquared);
    const float AxisX = -Y * SideScale;
    const float AxisY = X * SideScale;
    const float Both = AxisX * AxisY * (1.0f - Z);

    return { AkVector{ AxisX * AxisX * (1.0f - Z) + Z, Both, -X }, AkVector{ Both, AxisY * AxisY * (1.0f - Z) + Z, -Y }, Direction };
}

/** @brief How the listener's directions look from the place: the other way round. */
static AkVector ToPlace(const AkMatrix3& Turn, const AkVector& Vector) noexcept
{
    return { AkDot(Turn[0], Vector), AkDot(Turn[1], Vector), AkDot(Turn[2], Vector) };
}

static AkVector FromPlace(const AkMatrix3& Turn, const AkVector& Vector) noexcept
{
    return AkAdd(AkAdd(AkScale(Turn[0], Vector.m_X), AkScale(Turn[1], Vector.m_Y)), AkScale(Turn[2], Vector.m_Z));
}

/**
 * @brief Without a spread: the direction of the place, but for what the polynomials leave over, a degree or so. 0x1409A4270 (read).
 *
 * Retail draws the front to the place by angles, with the first terms of arc sine, sine and cosine, and the last two do not quite reach
 * their ends at a right angle.
 */
static AkVector GetPointDirection(const AkMatrix3& Turn) noexcept
{
    static constexpr float kArcSine[] = { 1.085865f, -0.35786f, 0.71908802f };
    static constexpr float kSineCubic = 0.16666667f;
    static constexpr float kCosineFourth = 0.041666668f;
    static constexpr float kRightAngle = std::numbers::pi_v<float> / 2.0f;
    static constexpr float kRightAngleSquared = kRightAngle * kRightAngle;

    const auto Cosine = [](float AngleSquared) { return (AngleSquared * kCosineFourth - 0.5f) * AngleSquared + 1.0f; };

    const AkVector Front = ToPlace(Turn, { 0.0f, 0.0f, 1.0f });
    const float ZSquared = Front.m_Z * Front.m_Z;
    const float Angle = ((ZSquared * kArcSine[2] + kArcSine[1]) * ZSquared + kArcSine[0]) * Front.m_Z;
    const float SideScale = Cosine(kRightAngleSquared) / Cosine(Angle * Angle);
    const float NewZ = (1.0f - kRightAngleSquared * kSineCubic) * kRightAngle;

    return FromPlace(Turn, { Front.m_X * SideScale, Front.m_Y * SideScale, NewZ });
}

/** @brief The speakers that a sound's channels are taken from, in the order of the angles that they get. The one for the deepest tones
 * has none. */
static std::vector<uint32_t> GetInputRing(uint32_t InputSpeakers)
{
    std::vector<uint32_t> Channels;

    for (const uint32_t Speaker : { AkSpeaker_BackLeft, AkSpeaker_SideLeft, AkSpeaker_FrontLeft, AkSpeaker_FrontCenter,
                                    AkSpeaker_FrontRight, AkSpeaker_SideRight, AkSpeaker_BackRight })
    {
        if ((InputSpeakers & Speaker) != 0)
        {
            Channels.push_back(AkGetChannel(InputSpeakers, Speaker));
        }
    }

    return Channels;
}

AkMixMatrix AkGetSpaceMatrix(uint32_t InputSpeakers, uint32_t OutputSpeakers, const AkVector& Place, const AkSpaceSettings& Settings)
{
    static constexpr float kPercent = 0.01f;

    const std::vector<uint32_t> Inputs = GetInputRing(InputSpeakers);

    if (Inputs.empty() || (OutputSpeakers & AkSpeakers_Stereo) != AkSpeakers_Stereo)
    {
        return AkGetMixMatrix(InputSpeakers, OutputSpeakers, Settings.m_Center);
    }

    AkMixMatrix Matrix;
    Matrix.m_InputCount = static_cast<uint32_t>(std::popcount(InputSpeakers));
    Matrix.m_OutputCount = static_cast<uint32_t>(std::popcount(OutputSpeakers));

    const auto ChannelCount = static_cast<uint32_t>(Inputs.size());
    const float Spread = Settings.m_Spread * kPercent;
    const AkMatrix3 Turn = TurnFrontTo(Place);
    const std::vector<AkVector> Cloud = Spread != 0.0f ? MakeCloud(ChannelCount, Settings.m_Focus) : std::vector<AkVector>(1);

    const bool HasCenter = (OutputSpeakers & AkSpeaker_FrontCenter) != 0;
    const float CenterShare = HasCenter ? Settings.m_Center : 0.0f;
    const SpeakerRing WithCenter(OutputSpeakers, true);
    const SpeakerRing WithoutCenter(OutputSpeakers, false);

    for (uint32_t Input = 0; Input < ChannelCount; ++Input)
    {
        // The channels lie evenly on a circle, the middle of them in front.
        const float FromMiddle = static_cast<float>(Input) - static_cast<float>(ChannelCount - 1) / 2.0f;
        const float Angle = 2.0f * std::numbers::pi_v<float> * FromMiddle / static_cast<float>(ChannelCount);
        const float Sine = std::sin(Angle);
        const float Cosine = std::cos(Angle);
        float* Gains = Matrix.m_Gains[Inputs[Input]];

        for (const AkVector& Point : Cloud)
        {
            AkVector Direction;

            if (Spread == 0.0f)
            {
                Direction = GetPointDirection(Turn);
            }
            else
            {
                const AkVector Around = { Point.m_X * Cosine + Point.m_Z * Sine, Point.m_Y, Point.m_Z * Cosine - Point.m_X * Sine };
                Direction = FromPlace(Turn, DrawToFront(ToPlace(Turn, Around), BendShare(Spread - 0.5f)));
            }

            if (CenterShare > 0.0f)
            {
                WithCenter.AddPoint(Direction, CenterShare, Gains);
            }

            if (CenterShare < 1.0f)
            {
                WithoutCenter.AddPoint(Direction, 1.0f - CenterShare, Gains);
            }
        }

        const float Average = 1.0f / static_cast<float>(ChannelCount * Cloud.size());

        for (uint32_t Output = 0; Output < Matrix.m_OutputCount; ++Output)
        {
            Gains[Output] = std::sqrt(Gains[Output] * Average);
        }
    }

    if ((InputSpeakers & OutputSpeakers & AkSpeaker_LowFrequency) != 0)
    {
        Matrix.m_Gains[AkGetChannel(InputSpeakers, AkSpeaker_LowFrequency)][AkGetChannel(OutputSpeakers, AkSpeaker_LowFrequency)] = 1.0f;
    }

    return Matrix;
}
