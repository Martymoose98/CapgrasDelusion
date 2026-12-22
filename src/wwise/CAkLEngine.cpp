#include "wwise/CAkLEngine.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "wwise/CAkTransition.h"

// ---- Buses -----------------------------------------------------------------------------------------------------------------------

uint32_t CAkLEngine::GetSpeakers(const CAkBus* Node) noexcept
{
    // One that does not say has as many as the one above it; the highest has the device's.
    for (; Node != nullptr; Node = Node->GetParent())
    {
        if (Node->GetSpeakers() != 0)
        {
            return Node->GetSpeakers();
        }
    }

    return AkSpeakers_Stereo;
}

CAkLEngine::Bus& CAkLEngine::GetBus(const CAkBus& Node)
{
    const auto [Found, IsNew] = m_Buses.try_emplace(&Node);
    Bus& Mixed = Found->second;

    if (!IsNew)
    {
        return Mixed;
    }

    Mixed.m_Speakers = GetSpeakers(&Node);
    const auto ChannelCount = static_cast<uint32_t>(std::popcount(Mixed.m_Speakers));
    Mixed.m_Samples.assign(size_t{ kAkFramesPerTick } * ChannelCount, 0.0f);

    for (const AkFxSlot& Slot : Node.GetEffects())
    {
        if (Slot.m_bIsBypassed)
        {
            continue;
        }

        if (std::unique_ptr<CAkEffect> Effect = m_CreateEffect(Slot))
        {
            Effect->Init(ChannelCount, kAkSampleRate);
            Mixed.m_Effects.push_back(std::move(Effect));
        }
        else
        {
            // Without its effect, an auxiliary bus would only make the sound louder.
            Mixed.m_bIsSilent |= Node.IsAuxiliary();
        }
    }

    if (std::find(m_Order.begin(), m_Order.end(), &Node) == m_Order.end())
    {
        Sort(Node);
    }

    return Mixed;
}

void CAkLEngine::Sort(const CAkBus& Node)
{
    if (std::find(m_Order.begin(), m_Order.end(), &Node) != m_Order.end())
    {
        return;
    }

    // Its targets first. A bus that sends to itself by a detour is heard there one tick later.
    std::vector<const CAkBus*> Targets(Node.GetSendTargets().begin(), Node.GetSendTargets().end());
    Targets.push_back(Node.FindMixingParent());

    for (const CAkBus* Target : Targets)
    {
        if (Target != nullptr)
        {
            Sort(*Target);
        }
    }

    if (std::find(m_Order.begin(), m_Order.end(), &Node) == m_Order.end())
    {
        m_Order.push_back(&Node);
    }
}

void CAkLEngine::Mix(const CAkBus* Bus, const float* Input, const AkMixMatrix& Last, const AkMixMatrix& Next, uint32_t StartFrame,
                     uint32_t FrameCount, uint32_t StepCount)
{
    m_Output.resize(size_t{ kAkFramesPerTick } * kAkOutputChannels);
    float* Samples = m_Output.data();

    if (Bus != nullptr)
    {
        CAkLEngine::Bus& Mixed = GetBus(*Bus);
        Mixed.m_bHasInput = true;
        Samples = Mixed.m_Samples.data();
    }

    AkMixInto(Samples + size_t{ StartFrame } * Next.m_OutputCount, Input, Last, Next, FrameCount, StepCount);
}

bool CAkLEngine::ApplyEffects(Bus& Mixed)
{
    const auto ChannelCount = static_cast<uint32_t>(std::popcount(Mixed.m_Speakers));
    bool HasSound = Mixed.m_bHasInput;

    if (Mixed.m_Effects.empty())
    {
        return HasSound;
    }

    // Effects want one array per channel, the deepest tones last.
    std::vector<float> Samples(size_t{ kAkFramesPerTick } * ChannelCount);
    std::vector<float*> Channels;

    for (const bool IsLast : { false, true })
    {
        for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
        {
            const bool IsLowFrequency = (Mixed.m_Speakers & AkSpeaker_LowFrequency) != 0 &&
                                        Channel == AkGetChannel(Mixed.m_Speakers, AkSpeaker_LowFrequency);

            if (IsLowFrequency == IsLast)
            {
                Channels.push_back(Samples.data() + size_t{ Channel } * kAkFramesPerTick);
            }
        }
    }

    for (size_t Index = 0; Index < Mixed.m_Samples.size(); ++Index)
    {
        Samples[Index % ChannelCount * kAkFramesPerTick + Index / ChannelCount] = Mixed.m_Samples[Index];
    }

    for (const std::unique_ptr<CAkEffect>& Effect : Mixed.m_Effects)
    {
        HasSound = Effect->Execute(Channels, kAkFramesPerTick, HasSound);
    }

    for (size_t Index = 0; Index < Mixed.m_Samples.size(); ++Index)
    {
        Mixed.m_Samples[Index] = Samples[Index % ChannelCount * kAkFramesPerTick + Index / ChannelCount];
    }

    return HasSound;
}

void CAkLEngine::Send(Connection& Way, const Bus& From, const CAkBus* Target, const AkBusOutput& Level)
{
    const float Gain = AkDecibelsToGain(Level.m_VolumeDb) * Level.m_MuteRatio;
    const float LastGain = Way.m_LastGain.value_or(Gain);
    Way.m_LastGain = Gain;

    if (Gain == 0.0f && LastGain == 0.0f)
    {
        return;
    }

    m_Filtered = From.m_Samples;
    Way.m_Filter.Process(m_Filtered.data(), static_cast<uint32_t>(std::popcount(From.m_Speakers)), kAkFramesPerTick, Level.m_LowPass,
                         Level.m_HighPass);

    const AkMixMatrix Matrix = AkGetMixMatrix(From.m_Speakers, GetSpeakers(Target), 0.0f);
    Mix(Target, m_Filtered.data(), AkScale(Matrix, LastGain), AkScale(Matrix, Gain), 0, kAkFramesPerTick);
}

void CAkLEngine::Perform(float* Output, const AkParamContext& Context)
{
    m_Output.resize(size_t{ kAkFramesPerTick } * kAkOutputChannels);

    // Whoever is reached for the first time stands above, so that the list behind the place does not change.
    for (size_t Place = m_Order.size(); Place > 0; --Place)
    {
        const CAkBus& Node = *m_Order[Place - 1];
        const auto Found = m_Buses.find(&Node);

        if (Found == m_Buses.end())
        {
            continue;
        }

        if (Found->second.m_bIsSilent || !ApplyEffects(Found->second))
        {
            m_Buses.erase(Found);
            continue;
        }

        // References into the map stay as they are when others are added.
        Bus& Mixed = Found->second;

        for (size_t Index = 0; Index < CAkBus::kSendCount; ++Index)
        {
            if (const CAkBus* Target = Node.GetSendTargets()[Index])
            {
                AkBusOutput Level;
                Level.m_VolumeDb = Node.GetSendVolumeDb(Index, Context);
                Send(Mixed.m_Sends[Index], Mixed, Target, Level);
            }
        }

        Send(Mixed.m_Output, Mixed, Node.FindMixingParent(), Node.GetOutput(Context));
        std::fill(Mixed.m_Samples.begin(), Mixed.m_Samples.end(), 0.0f);
        Mixed.m_bHasInput = false;
    }

    std::copy(m_Output.begin(), m_Output.end(), Output);
    std::fill(m_Output.begin(), m_Output.end(), 0.0f);
}

void CAkLEngine::Clear(void)
{
    m_Buses.clear();
    m_Order.clear();
    m_Output.clear();
}
