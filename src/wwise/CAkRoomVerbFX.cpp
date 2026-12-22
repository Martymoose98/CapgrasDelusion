#include "wwise/CAkRoomVerbFX.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "wwise/AkRecordReader.h"

static constexpr float kSecondsPerMillisecond = 0.001f;
static constexpr float kPerPercent = 0.01f;
static constexpr float kHalfPower = 0.70710599f; // retail's root of one half, 0x3F3504E6

static uint32_t MillisecondsToFrames(float Milliseconds, uint32_t SampleRate) noexcept
{
    return static_cast<uint32_t>(std::max(Milliseconds * kSecondsPerMillisecond * static_cast<float>(SampleRate), 0.0f));
}

/** @brief A line that is there at all has four frames (0x140A53B80, read). */
static uint32_t GetLineLength(uint32_t FrameCount) noexcept
{
    static constexpr uint32_t kShortest = 4;

    return FrameCount == 0 ? 0 : std::max(FrameCount, kShortest);
}

// ---- Settings --------------------------------------------------------------------------------------------------------------------

/** @brief The reverb's level lies 3 dB below what is set (0x140A52C40, read). */
static float GetReverbLevelGain(float Decibels) noexcept
{
    static constexpr float kDecadesPerDecibel = 0.05f;
    static constexpr float kLessDecades = 0.15f;

    return std::pow(10.0f, Decibels * kDecadesPerDecibel - kLessDecades);
}

bool CAkRoomVerbFX::SetParamsBlock(std::span<const uint8_t> Bytes)
{
    static constexpr uint32_t kToneFilterValues = 9;   // gain, frequency and width of three filters
    static constexpr uint32_t kToneFilterChoices = 6;  // place and shape of each

    AkRecordReader Record(Bytes);
    Params New;
    New.m_DecayTime = Record.Read<float>();
    New.m_HighFrequencyRatio = Record.Read<float>();
    New.m_Diffusion = Record.Read<float>();
    New.m_Levels.m_StereoWidth = Record.Read<float>();
    Record.Skip(kToneFilterValues * sizeof(float));
    New.m_Levels.m_Front = AkGetReverbGain(Record.Read<float>());
    New.m_Levels.m_Rear = AkGetReverbGain(Record.Read<float>());
    New.m_Levels.m_Center = AkGetReverbGain(Record.Read<float>());
    New.m_Levels.m_Lfe = AkGetReverbGain(Record.Read<float>());
    New.m_Levels.m_Dry = AkGetReverbGain(Record.Read<float>());
    New.m_Levels.m_Reflections = AkGetReverbGain(Record.Read<float>());
    New.m_Levels.m_Reverb = GetReverbLevelGain(Record.Read<float>());

    New.m_bHasReflections = Record.Read<uint8_t>() != 0;
    New.m_Pattern = Record.Read<uint32_t>();
    New.m_ReverbDelay = Record.Read<float>();
    New.m_RoomSize = Record.Read<float>();
    New.m_FrontRearDelay = Record.Read<float>();
    New.m_Density = Record.Read<float>();
    New.m_RoomShape = Record.Read<float>();
    New.m_UnitCount = Record.Read<uint32_t>();
    New.m_bHasToneControls = Record.Read<uint8_t>() != 0;
    Record.Skip(kToneFilterChoices * sizeof(uint32_t));
    New.m_InputCenterGain = AkGetReverbGain(Record.Read<float>());
    New.m_InputLfeGain = AkGetReverbGain(Record.Read<float>());

    New.m_LineTimeMin = Record.Read<float>();
    New.m_LineTimeMax = Record.Read<float>();
    New.m_LineTimeSpread = Record.Read<float>();
    New.m_ShapeMin = Record.Read<float>();
    New.m_ShapeMax = Record.Read<float>();
    New.m_DiffuserTimeRatio = Record.Read<float>();
    New.m_DiffuserTimeMax = Record.Read<float>();
    New.m_DiffuserTimeSpread = Record.Read<float>();
    New.m_SteadyStateFrequency = Record.Read<float>();
    New.m_UnitDelay = Record.Read<float>();
    New.m_UnitDelaySpread = Record.Read<float>();

    static constexpr uint32_t kMaxUnitCount = 16; // retail's designer offers no more, and its loops have room for no more

    if (!Record.IsFine() || New.m_UnitCount == 0 || New.m_UnitCount > kMaxUnitCount)
    {
        return false;
    }

    if (New.m_bHasToneControls)
    {
        capgras::NotBuilt(0x140A51AC0, "RoomVerb's three filters for the tone");
    }

    m_Params = New;

    return true;
}

void CAkRoomVerbFX::SetParam(uint16_t ParamId, float Value)
{
    static constexpr float kQuietest = -96.3f; // decibels
    static constexpr float kMaxDiffusion = 100.0f;
    static constexpr float kMaxWidth = 180.0f;

    const float Decibels = std::clamp(Value, kQuietest, 0.0f);

    switch (ParamId)
    {
    case ParamId_DecayTime:
        m_Params.m_DecayTime = Value;
        m_bIsDecayDirty = true;
        break;
    case ParamId_HighFrequencyRatio:
        m_Params.m_HighFrequencyRatio = Value;
        m_bIsDecayDirty = true;
        break;
    case ParamId_Diffusion:
        m_Params.m_Diffusion = std::clamp(Value, 0.0f, kMaxDiffusion);
        m_bIsDiffusionDirty = true;
        break;
    case ParamId_StereoWidth:
        m_Params.m_Levels.m_StereoWidth = std::clamp(Value, 0.0f, kMaxWidth);
        break;
    case ParamId_FrontLevel:
        m_Params.m_Levels.m_Front = AkGetReverbGain(Decibels);
        break;
    case ParamId_RearLevel:
        m_Params.m_Levels.m_Rear = AkGetReverbGain(Decibels);
        break;
    case ParamId_CenterLevel:
        m_Params.m_Levels.m_Center = AkGetReverbGain(Decibels);
        break;
    case ParamId_LfeLevel:
        m_Params.m_Levels.m_Lfe = AkGetReverbGain(Decibels);
        break;
    case ParamId_DryLevel:
        m_Params.m_Levels.m_Dry = AkGetReverbGain(Decibels);
        break;
    case ParamId_ReflectionsLevel:
        m_Params.m_Levels.m_Reflections = AkGetReverbGain(Decibels);
        break;
    case ParamId_ReverbLevel:
        m_Params.m_Levels.m_Reverb = GetReverbLevelGain(Decibels);
        break;
    default:
        capgras::NotBuilt(0x140A4AAC0, "a value of the game that changes RoomVerb's room or its filters");
        break;
    }
}

// ---- Setup -----------------------------------------------------------------------------------------------------------------------

/**
 * @brief Which channel takes what, by their count: the front ones, the low frequencies last. Retail has a loop for each kind:
 * 0x140A4D240 (one and two), 0x140A4DDF0 (three and four), 0x140A4EC80 (five and six), 0x140A4FAB0 (seven and eight), all read.
 */
std::span<const CAkRoomVerbFX::Speaker> CAkRoomVerbFX::GetSpeakers(uint32_t ChannelCount) noexcept
{
    using enum Speaker::Side;

    static constexpr Speaker kFrontLeft = { 0, Left, &Levels::m_Front, true, false };
    static constexpr Speaker kFrontRight = { 0, Right, &Levels::m_Front, true, false };
    static constexpr Speaker kCenter = { 1, Middle, &Levels::m_Center, false, false };
    static constexpr Speaker kLfe = { 1, Middle, &Levels::m_Lfe, false, false };
    static constexpr Speaker kRearLeft = { 2, Left, &Levels::m_Rear, true, true };
    static constexpr Speaker kRearRight = { 2, Right, &Levels::m_Rear, true, true };

    static constexpr Speaker kMono[] = { { 0, Middle, nullptr, true, false } };
    static constexpr Speaker kStereo[] = { { 0, Left, nullptr, true, false }, { 0, Right, nullptr, true, false } };
    static constexpr Speaker kQuad[] = {
        kFrontLeft, kFrontRight, { 1, Left, &Levels::m_Rear, true, true }, { 1, Right, &Levels::m_Rear, true, true }
    };
    static constexpr Speaker kSurround[] = { kFrontLeft, kFrontRight, kCenter, kRearLeft, kRearRight, kLfe };
    static constexpr Speaker kLargeSurround[] = { kFrontLeft, kFrontRight, kCenter, kRearLeft, kRearRight, kRearLeft, kRearRight, kLfe };

    switch (ChannelCount)
    {
    case 0:
        return {};
    case 1:
        return kMono;
    case 2:
        return kStereo;
    case 4:
        return kQuad;
    case 3:
    case 5:
    case 6:
        return std::span(kSurround).first(ChannelCount);
    default:
        return std::span(kLargeSurround).first(std::min<size_t>(ChannelCount, std::size(kLargeSurround)));
    }
}

/** @brief 0x140A4A6E0 and 0x140A50DF0 (read). */
void CAkRoomVerbFX::Init(uint32_t ChannelCount, uint32_t SampleRate)
{
    static constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

    m_SampleRate = SampleRate;
    m_Speakers = GetSpeakers(ChannelCount);
    m_PairCount = 0;

    for (const Speaker& Target : m_Speakers)
    {
        m_PairCount = std::max(m_PairCount, Target.m_Pair + 1);
    }

    m_Levels = m_Params.m_Levels;
    m_SteadyStateFeedback = 1.0f - kTwoPi / static_cast<float>(SampleRate) * m_Params.m_SteadyStateFrequency;
    m_SteadyStateFilters = {};

    SetupUnits();
    SetupReflections();
    SetupDiffusers();
    m_ReverbDelay.Reset(GetLineLength(MillisecondsToFrames(m_Params.m_ReverbDelay, SampleRate)));
}

/**
 * @brief How long the units' lines are: all together from the shortest to the longest, and each unit gets some of every size.
 * 0x140A51710 (read).
 */
void CAkRoomVerbFX::SetupUnits(void)
{
    static constexpr uint32_t kLineSeed = 7032007;
    static constexpr uint32_t kInputSeed = 29101977;

    const uint32_t UnitCount = m_Params.m_UnitCount;
    const uint32_t LineCount = UnitCount * kUnitLineCount;
    m_Units.assign(UnitCount, {});
    m_UnitGain = 1.0f / std::sqrt(static_cast<float>(UnitCount)) * std::numbers::sqrt2_v<float>; // half of them sound on each side

    // 0x140A48E00 (read).
    const float Middle = (m_Params.m_LineTimeMax - m_Params.m_LineTimeMin) * kPerPercent * m_Params.m_Density + m_Params.m_LineTimeMin;
    const float Shape = (m_Params.m_ShapeMax - m_Params.m_ShapeMin) * kPerPercent * m_Params.m_RoomShape + m_Params.m_ShapeMin;
    const float Shortest = Shape * Middle;
    const float Longest = Middle - Shortest + Middle;
    const float Step = 1.0f / static_cast<float>(static_cast<int32_t>(LineCount) - 1);

    AkReverbRandom LineRandom(kLineSeed);
    std::vector<float> Times(LineCount);

    for (uint32_t Line = 0; Line < LineCount; ++Line)
    {
        const float Time = static_cast<float>(Line) * (Longest - Shortest) * Step + Shortest;
        Times[Line] = LineRandom.Spread(Time, m_Params.m_LineTimeSpread);
    }

    std::sort(Times.begin(), Times.end());
    uint32_t Length = 0;

    for (uint32_t Line = 0; Line < LineCount; ++Line)
    {
        Length = AkGetPrimeLength(MillisecondsToFrames(Times[Line], m_SampleRate), Length);
        m_Units[Line % UnitCount].m_Lines[Line / UnitCount].Reset(GetLineLength(Length));
    }

    // The units follow each other, each a little later than the one before.
    AkReverbRandom InputRandom(kInputSeed);

    for (Unit& Target : m_Units)
    {
        const float Time = InputRandom.Spread(m_Params.m_UnitDelay / static_cast<float>(UnitCount), m_Params.m_UnitDelaySpread);
        Target.m_InputDelay.Reset(std::max(GetLineLength(MillisecondsToFrames(Time, m_SampleRate)), GetLineLength(1)));
    }

    UpdateDecay();
}

/** @brief 0x140A48BF0 (read). */
void CAkRoomVerbFX::SetupDiffusers(void)
{
    static constexpr uint32_t kSeed = 3072007;

    AkReverbRandom Random(kSeed);
    std::array<float, kDiffuserCount> Times;
    float Time = m_Params.m_DiffuserTimeMax;

    for (float& Target : Times)
    {
        Target = Random.Spread(Time, m_Params.m_DiffuserTimeSpread);
        Time = Time * (m_Params.m_DiffuserTimeRatio * kPerPercent);
    }

    std::sort(Times.begin(), Times.end());
    uint32_t Length = 0;

    for (uint32_t Index = 0; Index < kDiffuserCount; ++Index)
    {
        Length = AkGetPrimeLength(MillisecondsToFrames(Times[Index], m_SampleRate), Length);
        m_Diffusers[Index].m_Input.Reset(Length);
        m_Diffusers[Index].m_Output.Reset(Length);
    }

    UpdateDiffusion();
}

/** @brief 0x140A514A0, 0x140A51610 and 0x140A51560 (read). */
void CAkRoomVerbFX::SetupReflections(void)
{
    const AkERPattern* Pattern = m_Params.m_bHasReflections ? m_Patterns.Find(m_Params.m_Pattern) : nullptr;
    m_Reflections = {};
    m_ReflectionsDelay.Reset(0);

    for (AkReverbDelay& Delay : m_RearDelays)
    {
        Delay.Reset(GetLineLength(MillisecondsToFrames(m_Params.m_FrontRearDelay, m_SampleRate)));
    }

    if (Pattern == nullptr || Pattern->m_Left.empty() || Pattern->m_Right.empty())
    {
        return;
    }

    const float Scale = std::pow(2.0f, m_Params.m_RoomSize * kPerPercent);
    const float First = std::min(Scale * Pattern->m_Right[0].m_Time, Scale * Pattern->m_Left[0].m_Time);
    const auto FirstFrame = static_cast<uint32_t>(First * static_cast<float>(m_SampleRate) * kSecondsPerMillisecond);
    m_ReflectionsDelay.Reset(GetLineLength(FirstFrame));
    m_Reflections.Setup(*Pattern, Scale, m_SampleRate);
}

void CAkRoomVerbFX::UpdateDecay(void)
{
    for (Unit& Target : m_Units)
    {
        Target.SetDecay(m_Params.m_DecayTime, m_Params.m_HighFrequencyRatio, m_SampleRate);
    }

    const float Seconds = m_Params.m_ReverbDelay * kSecondsPerMillisecond + m_Params.m_DecayTime;
    m_TailLength = static_cast<uint32_t>(std::max(Seconds * static_cast<float>(m_SampleRate), 0.0f));
    m_bIsDecayDirty = false;
}

/** @brief The more diffusion, the more of the four filters are at work, the longest first. In 0x140A4A6E0 and 0x140A50BD0 (read). */
void CAkRoomVerbFX::UpdateDiffusion(void)
{
    static constexpr float kMaxGain = 0.61803f;          // the golden ratio's smaller part, as retail rounds it
    static constexpr float kGainPerPercent = 0.0247212f; // all four of them over 100 percent

    for (uint32_t Index = 0; Index < kDiffuserCount; ++Index)
    {
        const auto LongerCount = static_cast<float>(kDiffuserCount - 1 - Index);
        m_Diffusers[Index].m_Gain = std::clamp(m_Params.m_Diffusion * kGainPerPercent - LongerCount * kMaxGain, 0.0f, kMaxGain);
    }

    m_bIsDiffusionDirty = false;
}

// ---- The parts -------------------------------------------------------------------------------------------------------------------

/** @brief The echoes of both ears lie on every fourth frame; of two on the same one the second is dropped. */
void CAkRoomVerbFX::Reflections::Setup(const AkERPattern& Pattern, float Scale, uint32_t SampleRate)
{
    static constexpr uint32_t kGrid = 4;

    const auto Rate = static_cast<float>(SampleRate);
    const float First = std::min(Pattern.m_Left.front().m_Time, Pattern.m_Right.front().m_Time) * Scale;
    const float Last = std::max(Pattern.m_Left.back().m_Time, Pattern.m_Right.back().m_Time) * Scale;
    const auto Length = std::max(static_cast<uint32_t>((Last - First) * kSecondsPerMillisecond * Rate), kGrid) / kGrid * kGrid;

    const auto AddTaps = [=](const std::vector<AkERTap>& From, std::vector<Tap>& To)
    {
        for (const AkERTap& Echo : From)
        {
            const auto Frame = static_cast<uint32_t>(std::max((Scale * Echo.m_Time - First) * kSecondsPerMillisecond * Rate, 0.0f));
            const uint32_t Delay = std::min(Frame / kGrid * kGrid, Length - kGrid);

            if (To.empty() || To.back().m_Delay != Delay)
            {
                To.push_back({ Delay, Echo.m_Gain });
            }
        }
    };

    AddTaps(Pattern.m_Left, m_Taps[0]);
    AddTaps(Pattern.m_Right, m_Taps[1]);
    m_History.assign(size_t{ Length } + kChunkLength, 0.0f);
    m_Position = 0;
}

void CAkRoomVerbFX::Reflections::Process(std::span<const float> Input, StereoChunk& Output)
{
    for (Chunk& Side : Output)
    {
        std::fill_n(Side.begin(), Input.size(), 0.0f);
    }

    if (m_History.empty())
    {
        return;
    }

    const size_t BeforeEnd = std::min(Input.size(), m_History.size() - m_Position);
    std::copy_n(Input.begin(), BeforeEnd, m_History.begin() + m_Position);
    std::copy(Input.begin() + BeforeEnd, Input.end(), m_History.begin());

    for (uint32_t Side = 0; Side < kSideCount; ++Side)
    {
        for (const Tap& Echo : m_Taps[Side])
        {
            size_t From = (m_Position + m_History.size() - Echo.m_Delay) % m_History.size();

            for (size_t Frame = 0; Frame < Input.size();)
            {
                const size_t Count = std::min(Input.size() - Frame, m_History.size() - From);
                const float* Source = m_History.data() + From;
                float* Target = Output[Side].data() + Frame;

                for (size_t Index = 0; Index < Count; ++Index)
                {
                    Target[Index] += Source[Index] * Echo.m_Gain;
                }

                Frame += Count;
                From = 0;
            }
        }
    }

    m_Position = (m_Position + Input.size()) % m_History.size();
}

void CAkRoomVerbFX::Diffuser::Process(std::span<float> Samples) noexcept
{
    for (float& Sample : Samples)
    {
        const float Output = (Sample - m_Output.Peek()) * m_Gain + m_Input.Peek();
        m_Input.Push(Sample);
        m_Output.Push(Output);
        Sample = Output;
    }
}

/** @brief Jot's formulas again: 0x140A53F00 finds how dull the longest line can be made, 0x140A53E40 the factors (read). */
void CAkRoomVerbFX::Unit::SetDecay(float DecayTime, float HighFrequencyRatio, uint32_t SampleRate)
{
    static constexpr double kDecadesPerDecay = -3.0; // -60 dB
    static constexpr double kQuarterOfLn10 = std::numbers::ln10 / 4.0;
    static constexpr double kMaxFeedback = 0.999;

    const double DecayFrames = double{ DecayTime } * SampleRate;
    const auto GetGain = [=](const AkReverbDelay& Line) { return std::pow(10.0, Line.GetLength() * kDecadesPerDecay / DecayFrames); };

    double Damping = 1.0 - double{ HighFrequencyRatio } * HighFrequencyRatio;
    const double LongestLoss = std::log10(GetGain(m_Lines.back())) * kQuarterOfLn10;

    if (LongestLoss * Damping > 1.0)
    {
        Damping = 1.0 / LongestLoss;
    }

    const auto StableRatio = static_cast<float>(std::sqrt(1.0 - Damping));

    for (uint32_t Line = 0; Line < kUnitLineCount; ++Line)
    {
        const double Gain = GetGain(m_Lines[Line]);
        const double Loss = std::log10(Gain) * kQuarterOfLn10 * (1.0 - double{ StableRatio } * StableRatio);
        const double Feedback = std::min(Loss, kMaxFeedback);
        m_Gains[Line] = static_cast<float>((1.0 - Feedback) * Gain);
        m_Feedbacks[Line] = static_cast<float>(Feedback);
    }
}

/**
 * @brief Adds the unit's sound to one side of each pair. The pairs take the lines with signs of their own, so that they sound alike but not
 * the same: 0x140A54B20 for one pair, 0x140A54630 for two and 0x140A540E0 for three (the signs measured, the first also read).
 */
void CAkRoomVerbFX::Unit::Process(std::span<const float> Input, std::span<Chunk* const> Outputs) noexcept
{
    static constexpr float kReflection = -0.5f; // Householder's matrix for four lines

    for (size_t Frame = 0; Frame < Input.size(); ++Frame)
    {
        for (uint32_t Line = 0; Line < kUnitLineCount; ++Line)
        {
            m_States[Line] = m_Lines[Line].Peek() * m_Gains[Line] + m_Feedbacks[Line] * m_States[Line];
        }

        const auto [First, Second, Third, Fourth] = m_States;
        (*Outputs[0])[Frame] = First + Third + (*Outputs[0])[Frame] - (Second + Fourth);

        if (Outputs.size() > 1)
        {
            (*Outputs[1])[Frame] = First + Second + (*Outputs[1])[Frame] - (Third + Fourth);
        }

        if (Outputs.size() > 2)
        {
            (*Outputs[2])[Frame] = First + Fourth + (*Outputs[2])[Frame] - (Second + Third);
        }

        // Each line takes its neighbour's end, less a share of all.
        const float Shared = (First + Second + Third + Fourth) * kReflection + Input[Frame];
        m_Lines[0].Push(Shared + Second);
        m_Lines[1].Push(Shared + Third);
        m_Lines[2].Push(Shared + Fourth);
        m_Lines[3].Push(Shared + First);
    }
}

void CAkRoomVerbFX::SteadyStateFilter::Process(std::span<float> Samples, float Gain, float Feedback) noexcept
{
    for (float& Sample : Samples)
    {
        const float Input = Gain * Sample;
        m_PastOutput = Input - m_PastInput + m_PastOutput * Feedback;
        m_PastInput = Input;
        Sample = m_PastOutput;
    }
}

// ---- The sound -------------------------------------------------------------------------------------------------------------------

/** @brief All channels as one, as loud as they are together when they have nothing in common. 0x140A55050 (read). */
void CAkRoomVerbFX::AddUp(std::span<float* const> Channels, uint32_t Start, std::span<float> Output) const
{
    const float CenterGain = std::min(m_Params.m_InputCenterGain, 1.0f);
    const float LfeGain = std::min(m_Params.m_InputLfeGain, 1.0f);
    const bool IsMono = m_Speakers.size() == 1; // which is a center to retail

    const auto GetGain = [=](const Speaker& Source)
    {
        return IsMono || Source.m_Level == &Levels::m_Center ? CenterGain : Source.m_Level == &Levels::m_Lfe ? LfeGain : 1.0f;
    };

    float Power = 0.0f;

    for (const Speaker& Source : m_Speakers)
    {
        Power += GetGain(Source) * GetGain(Source);
    }

    const float Scale = std::sqrt(1.0f / Power);
    std::fill(Output.begin(), Output.end(), 0.0f);

    for (size_t Channel = 0; Channel < m_Speakers.size(); ++Channel)
    {
        const float Gain = Scale * GetGain(m_Speakers[Channel]);
        const float* Input = Channels[Channel] + Start;

        for (size_t Frame = 0; Frame < Output.size(); ++Frame)
        {
            Output[Frame] += Input[Frame] * Gain;
        }
    }
}

void CAkRoomVerbFX::ProcessChunk(std::span<float* const> Channels, uint32_t Start, uint32_t Count)
{
    Chunk ReflectionsInput;
    Chunk ReverbInput;
    const std::span<float> Echo = std::span(ReflectionsInput).first(Count);
    const std::span<float> Reverb = std::span(ReverbInput).first(Count);

    AddUp(Channels, Start, Echo);
    std::copy(Echo.begin(), Echo.end(), Reverb.begin());

    m_ReflectionsDelay.Process(Echo);
    m_Reflections.Process(Echo, m_FrontReflections);

    if (m_PairCount > 1)
    {
        m_RearReflections = m_FrontReflections;

        for (uint32_t Side = 0; Side < kSideCount; ++Side)
        {
            m_RearDelays[Side].Process(std::span(m_RearReflections[Side]).first(Count));
        }
    }

    m_ReverbDelay.Process(Reverb);

    for (Diffuser& Filter : m_Diffusers)
    {
        Filter.Process(Reverb);
    }

    for (StereoChunk& Pair : m_Pairs)
    {
        Pair = {};
    }

    for (size_t Index = 0; Index < m_Units.size(); ++Index)
    {
        std::array<Chunk*, kMaxPairCount> Outputs;

        for (uint32_t Pair = 0; Pair < kMaxPairCount; ++Pair)
        {
            Outputs[Pair] = &m_Pairs[Pair][Index % kSideCount];
        }

        m_Units[Index].m_InputDelay.Process(Reverb);
        m_Units[Index].Process(Reverb, std::span(Outputs).first(m_PairCount));
    }

    for (uint32_t Index = 0; Index < m_PairCount * kSideCount; ++Index)
    {
        Chunk& Samples = m_Pairs[Index / kSideCount][Index % kSideCount];
        m_SteadyStateFilters[Index].Process(std::span(Samples).first(Count), m_UnitGain, m_SteadyStateFeedback);
    }

    for (size_t Channel = 0; Channel < m_Speakers.size(); ++Channel)
    {
        MixSpeaker(m_Speakers[Channel], { Channels[Channel] + Start, Count });
    }

    m_Levels = m_Params.m_Levels;
}

/** @brief Adds two signals to a third, each with a factor on its way from one value to another. 0x140A552E0 (read). */
static void Mix(std::span<float> Output, const float* Left, const float* Right, const std::array<float, 3>& From,
                const std::array<float, 3>& To)
{
    const float Share = 1.0f / static_cast<float>(Output.size());
    std::array<float, 3> Gains = From;
    std::array<float, 3> Steps;

    for (size_t Index = 0; Index < Steps.size(); ++Index)
    {
        Steps[Index] = (To[Index] - From[Index]) * Share;
    }

    for (size_t Frame = 0; Frame < Output.size(); ++Frame)
    {
        Output[Frame] = Output[Frame] * Gains[0] + Left[Frame] * Gains[1] + Right[Frame] * Gains[2];

        for (size_t Index = 0; Index < Steps.size(); ++Index)
        {
            Gains[Index] += Steps[Index];
        }
    }
}

void CAkRoomVerbFX::MixSpeaker(const Speaker& Target, std::span<float> Output) const
{
    // How much of the pair's left and right: all of its own side at 180 degrees, the same of both at none.
    const auto GetPan = [&Target](const Levels& State) -> std::array<float, kSideCount>
    {
        static constexpr float kPerDegree = 0.0016271889f; // (1 - kHalfPower) / 180

        if (Target.m_Side == Speaker::Side::Middle)
        {
            return { kHalfPower, kHalfPower };
        }

        const float Near = State.m_StereoWidth * kPerDegree + kHalfPower;
        const float Far = std::sqrt(std::max(1.0f - Near * Near, 0.0f));

        return Target.m_Side == Speaker::Side::Left ? std::array{ Near, Far } : std::array{ Far, Near };
    };

    const auto GetGains = [&](const Levels& State, float Dry, float Level) -> std::array<float, 3>
    {
        const float Total = Target.m_Level == nullptr ? Level : Level * State.*Target.m_Level;
        const std::array<float, kSideCount> Pan = GetPan(State);

        return { Dry, Total * Pan[0], Total * Pan[1] };
    };

    const Levels& To = m_Params.m_Levels;
    const StereoChunk& Pair = m_Pairs[Target.m_Pair];
    Mix(Output, Pair[0].data(), Pair[1].data(), GetGains(m_Levels, m_Levels.m_Dry, m_Levels.m_Reverb), GetGains(To, To.m_Dry, To.m_Reverb));

    if (Target.m_bHasReflections && m_Params.m_bHasReflections)
    {
        const StereoChunk& Echoes = Target.m_bIsRear ? m_RearReflections : m_FrontReflections;
        Mix(Output, Echoes[0].data(), Echoes[1].data(), GetGains(m_Levels, 1.0f, m_Levels.m_Reflections),
            GetGains(To, 1.0f, To.m_Reflections));
    }
}

/** @brief 0x140A4A3E0 (read). */
bool CAkRoomVerbFX::Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput)
{
    if (m_Speakers.empty() || Channels.size() < m_Speakers.size())
    {
        return HasInput;
    }

    if (m_bIsDecayDirty)
    {
        UpdateDecay();
    }

    if (m_bIsDiffusionDirty)
    {
        UpdateDiffusion();
    }

    if (!m_Tail.Advance(HasInput, FrameCount, m_TailLength))
    {
        return false;
    }

    for (uint32_t Start = 0; Start < FrameCount; Start += kChunkLength)
    {
        ProcessChunk(Channels, Start, std::min(kChunkLength, FrameCount - Start));
    }

    return m_Tail.GoesOn();
}
