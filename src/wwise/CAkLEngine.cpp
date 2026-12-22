#include "wwise/CAkLEngine.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

#include "wwise/CAkTransition.h"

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

/** @brief The place of a speaker among those of a mask. */
static uint32_t GetChannel(uint32_t Speakers, uint32_t Speaker) noexcept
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

        Matrix.m_Gains[0][GetChannel(OutputSpeakers, AkSpeaker_FrontLeft)] = Side;
        Matrix.m_Gains[0][GetChannel(OutputSpeakers, AkSpeaker_FrontRight)] = Side;

        if (HasCenter)
        {
            Matrix.m_Gains[0][GetChannel(OutputSpeakers, AkSpeaker_FrontCenter)] = std::sqrt(Center);
        }

        return Matrix;
    }

    for (uint32_t Left = InputSpeakers; Left != 0; Left &= Left - 1)
    {
        const uint32_t Speaker = Left & (0 - Left);
        float* Gains = Matrix.m_Gains[GetChannel(InputSpeakers, Speaker)];

        if ((OutputSpeakers & Speaker) != 0)
        {
            Gains[GetChannel(OutputSpeakers, Speaker)] = 1.0f;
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
            Gains[GetChannel(OutputSpeakers, Found->m_Beside)] = 1.0f;
            continue;
        }

        for (const uint32_t Neighbour : Found->m_Front)
        {
            if ((OutputSpeakers & Neighbour) != 0)
            {
                Gains[GetChannel(OutputSpeakers, Neighbour)] = kHalfPower;
            }
        }
    }

    return Matrix;
}

void AkMixInto(float* Output, const float* Input, const AkMixMatrix& Matrix, uint32_t FrameCount, float Gain, float GainStep) noexcept
{
    for (uint32_t From = 0; From < Matrix.m_InputCount; ++From)
    {
        for (uint32_t To = 0; To < Matrix.m_OutputCount; ++To)
        {
            const float Share = Matrix.m_Gains[From][To];

            for (uint32_t Frame = 0; Frame < FrameCount && Share != 0.0f; ++Frame)
            {
                const float Sample = Input[size_t{ Frame } * Matrix.m_InputCount + From];
                const float FrameGain = Gain + GainStep * static_cast<float>(Frame);

                Output[size_t{ Frame } * Matrix.m_OutputCount + To] += Sample * (FrameGain * Share);
            }
        }
    }
}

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

void CAkLEngine::Mix(const CAkBus* Bus, const float* Input, uint32_t Speakers, uint32_t StartFrame, uint32_t FrameCount, float Gain,
                     float GainStep)
{
    m_Output.resize(size_t{ kAkFramesPerTick } * kAkOutputChannels);

    struct Target
    {
        float* m_pSamples;
        uint32_t m_Speakers;
    };

    Target To = { m_Output.data(), AkSpeakers_Stereo };

    if (Bus != nullptr)
    {
        CAkLEngine::Bus& Mixed = GetBus(*Bus);
        Mixed.m_bHasInput = true;
        To = { Mixed.m_Samples.data(), Mixed.m_Speakers };
    }

    const AkMixMatrix Matrix = AkGetMixMatrix(Speakers, To.m_Speakers);
    AkMixInto(To.m_pSamples + size_t{ StartFrame } * Matrix.m_OutputCount, Input, Matrix, FrameCount, Gain, GainStep);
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
                                        Channel == GetChannel(Mixed.m_Speakers, AkSpeaker_LowFrequency);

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
    Mix(Target, m_Filtered.data(), From.m_Speakers, 0, kAkFramesPerTick, LastGain,
        (Gain - LastGain) / static_cast<float>(kAkFramesPerTick));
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
