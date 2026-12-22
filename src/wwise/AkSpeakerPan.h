#pragma once

#include <cstdint>

#include "wwise/AkTransform.h"

/** @brief The loudspeakers of a sound or a bus, one bit each. The numbers are Windows'. */
enum AkSpeaker : uint32_t
{
    AkSpeaker_FrontLeft = 0x1,
    AkSpeaker_FrontRight = 0x2,
    AkSpeaker_FrontCenter = 0x4,
    AkSpeaker_LowFrequency = 0x8,
    AkSpeaker_BackLeft = 0x10,
    AkSpeaker_BackRight = 0x20,
    AkSpeaker_BackCenter = 0x100,
    AkSpeaker_SideLeft = 0x200,
    AkSpeaker_SideRight = 0x400,

    AkSpeakers_Mono = AkSpeaker_FrontCenter,
    AkSpeakers_Stereo = AkSpeaker_FrontLeft | AkSpeaker_FrontRight,
    AkSpeakers_5_1 = AkSpeakers_Stereo | AkSpeaker_FrontCenter | AkSpeaker_LowFrequency | AkSpeaker_SideLeft | AkSpeaker_SideRight,
    AkSpeakers_7_1 = AkSpeakers_5_1 | AkSpeaker_BackLeft | AkSpeaker_BackRight,
};

static constexpr uint32_t kAkMaxChannels = 8;

/** @brief The speakers of a sound file by its number of channels: the game has files of one, two and six. */
uint32_t AkGetSpeakers(uint32_t ChannelCount) noexcept;

/** @brief The place of a speaker among those of a mask. */
uint32_t AkGetChannel(uint32_t Speakers, uint32_t Speaker) noexcept;

/** @brief How loud each channel of the input is in each one of the output. The channels lie in the order of their bits. */
struct AkMixMatrix
{
    uint32_t m_InputCount = 0;
    uint32_t m_OutputCount = 0;
    float m_Gains[kAkMaxChannels][kAkMaxChannels] = {};
};

/**
 * @brief Without panning: each speaker to itself, or where it is missing, to its neighbours (0x14099D290 and 0x1409A3AB0, read, with the
 * tables from 0x140D28750 on). One channel goes to the middle, as far as Center says, and the rest to both sides (0x1409A01A0, read).
 * @param Center 0 to 1; the usual setting of a sound is 0
 */
AkMixMatrix AkGetMixMatrix(uint32_t InputSpeakers, uint32_t OutputSpeakers, float Center) noexcept;

/** @brief Both matrices, the second one as much as Share says. */
AkMixMatrix AkBlend(const AkMixMatrix& First, const AkMixMatrix& Second, float Share) noexcept;

/** @brief Every gain times a factor. */
AkMixMatrix AkScale(const AkMixMatrix& Matrix, float Gain) noexcept;

/** @brief A place that is set by hand, between the speakers. What Wwise calls a balance (0x1409A01A0, read). */
struct AkBalance
{
    float m_Right = 0.5f; // 0: left, 1: right
    float m_Front = 0.5f; // 0: behind
    float m_Center = 0.0f; // how much of what lies between left and right goes to the middle speaker
};

/**
 * @brief Moves a sound by hand. One channel is spread over all speakers around its place; of two, each stays on its side, and the place
 * says how loud it is there (0x1409A01A0, 0x1409A5360 and 0x1409A54D0, read). Others are not moved: the game has none.
 */
AkMixMatrix AkGetBalanceMatrix(uint32_t InputSpeakers, uint32_t OutputSpeakers, const AkBalance& Balance) noexcept;

/** @brief How a sound in space is heard from where the listener is. */
struct AkSpaceSettings
{
    float m_Spread = 0.0f; // 0 to 100: from a point to all around
    float m_Focus = 0.0f;  // 0 to 100: how far the channels of a sound are drawn together
    float m_Center = 0.0f; // 0 to 1, as in AkBalance
};

/**
 * @brief The gains of a sound at a place in space, from the listener's ears. Every channel is a cloud of points on a circle, all of them
 * when nothing is spread at one place; each point goes to the two speakers it lies between, and powers are added up. Height counts for
 * nothing. 0x1409A0F80 with 0x14099CC00, 0x1409A4270, 0x1409A4BF0, 0x14099DD60 and 0x14099CB10 (read), and their polynomials.
 *
 * The sound looks where the listener looks: the game has none with a direction of its own. Differs from retail on purpose: it takes the
 * processor's quick roots, which are off by up to 0.04 %, and not alike on all processors.
 *
 * @param Place relative to the listener: to the right, up, to the front
 */
AkMixMatrix AkGetSpaceMatrix(uint32_t InputSpeakers, uint32_t OutputSpeakers, const AkVector& Place, const AkSpaceSettings& Settings);

/**
 * @brief Adds frames to a stretch of the output; the channels of both are woven together. Every gain moves in a line.
 * @param Last what the gains are at the first frame
 * @param Next what they would be after StepCount frames, which can be more than there are
 */
void AkMixInto(float* Output, const float* Input, const AkMixMatrix& Last, const AkMixMatrix& Next, uint32_t FrameCount,
               uint32_t StepCount) noexcept;
