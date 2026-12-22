#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "wwise/AkSpeakerPan.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkEffect.h"
#include "wwise/CAkParameterNodeBase.h"
#include "wwise/CAkSrcLpHpFilter.h"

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
     * @param Last the gains at the start frame, for the speakers of the bus
     * @param Next what they would be StepCount frames later
     * @param StartFrame within the tick
     */
    void Mix(const CAkBus* Bus, const float* Input, const AkMixMatrix& Last, const AkMixMatrix& Next, uint32_t StartFrame,
             uint32_t FrameCount, uint32_t StepCount = kAkFramesPerTick);

    /** @brief AkSpeaker of a bus, or of the output. */
    static uint32_t GetSpeakers(const CAkBus* Node) noexcept;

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
