#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "wwise/AkTypes.h"
#include "wwise/CAkEffect.h"
#include "wwise/CAkParameterNodeBase.h"
#include "wwise/CAkSrcLpHpFilter.h"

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
 * @param Center 0 to 1
 */
AkMixMatrix AkGetMixMatrix(uint32_t InputSpeakers, uint32_t OutputSpeakers, float Center = 1.0f) noexcept;

/**
 * @brief Adds frames to a stretch of the output; the channels of both are woven together.
 * @param GainStep is added to the gain with every frame
 */
void AkMixInto(float* Output, const float* Input, const AkMixMatrix& Matrix, uint32_t FrameCount, float Gain, float GainStep) noexcept;

/** @brief Makes the plug-in of that share set or custom effect; null when there is none. */
using AkEffectFactory = std::function<std::unique_ptr<CAkEffect>(const AkFxSlot& Slot)>;

/**
 * @brief The buses at work: those that mix, with their effects and with what they send to others. All others are only numbers between two
 * of them. After Wwise's class of that name (0x1409AC940 and 0x1409FD5B0, read).
 *
 * Differs from retail on purpose: there a bus can be there several times, once for each listener.
 */
class CAkLEngine
{
public:
    explicit CAkLEngine(AkEffectFactory CreateEffect) : m_CreateEffect(std::move(CreateEffect)) {}

    /**
     * @brief Adds a sound's frames to a bus.
     * @param Bus one that mixes, or null for the output itself
     * @param StartFrame within the tick
     */
    void Mix(const CAkBus* Bus, const float* Input, uint32_t Speakers, uint32_t StartFrame, uint32_t FrameCount, float Gain,
             float GainStep);

    /** @brief Runs all buses, the lowest first, and puts what comes out at the top into Output: one tick of two channels. */
    void Perform(float* Output, const AkParamContext& Context);

    /** @brief Forgets all sound that is still in the buses. */
    void Clear(void);

    /** @brief How many buses are at work. */
    size_t GetBusCount(void) const noexcept { return m_Buses.size(); }

private:
    /** @brief The way from one bus to another. After Wwise's AkMixConnection. */
    struct Connection
    {
        std::optional<float> m_LastGain; // empty until it was used
        CAkSrcLpHpFilter m_Filter;
    };

    struct Bus
    {
        uint32_t m_Speakers = 0;
        std::vector<float> m_Samples;
        bool m_bHasInput = false;
        bool m_bIsSilent = false;
        std::vector<std::unique_ptr<CAkEffect>> m_Effects;
        Connection m_Output;
        Connection m_Sends[CAkBus::kSendCount];
    };

    Bus& GetBus(const CAkBus& Node);
    static uint32_t GetSpeakers(const CAkBus* Node) noexcept;

    /** @brief After all that it sends to: so that reading it backwards, every bus comes before its targets. */
    void Sort(const CAkBus& Node);

    /** @brief False when it is silent, and nothing in it goes on sounding. */
    static bool ApplyEffects(Bus& Mixed);
    void Send(Connection& Way, const Bus& From, const CAkBus* Target, const AkBusOutput& Level);

    AkEffectFactory m_CreateEffect;
    std::unordered_map<const CAkBus*, Bus> m_Buses;
    std::vector<const CAkBus*> m_Order;
    std::vector<float> m_Output; // of the tick
    std::vector<float> m_Filtered;
};
