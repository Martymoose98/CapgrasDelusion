#include "wwise/CAkModulator.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "wwise/CAkNodeModifiers.h"

static constexpr float kPercent = 0.01f;

// ---- What the banks say ----------------------------------------------------------------------------------------------------------

static uint32_t SecondsToFrames(float Seconds) noexcept
{
    return static_cast<uint32_t>(AkMillisecondsToFrames(double{ Seconds } * kAkMillisecondsPerSecond));
}

bool CAkModulator::SetInitialValues(AkRecordReader& Record)
{
    AkPropBundle Props;
    Props.Read(Record);
    std::vector<AkRangedProp> Ranged;
    ReadRangedProps(Record, Ranged);
    const std::vector<AkRtpcSubscription> Rtpcs = ReadRtpcList(Record);

    if (!Ranged.empty() || !Rtpcs.empty())
    {
        capgras::NotBuilt(0x1409E3390, "a modulator whose settings change by chance or with a value of the game");
    }

    const auto GetFloat = [&Props](AkModulatorPropId Id, float Default) { return Props.GetFloat(static_cast<AkPropId>(Id), Default); };
    const auto GetInt = [&Props](AkModulatorPropId Id, int32_t Default) { return Props.GetInt(static_cast<AkPropId>(Id), Default); };
    m_Scope = static_cast<AkModulatorScope>(GetInt(AkModulatorPropId_Scope, 0));

    // Above 11.7 Hz retail works a wave out for every frame (0x140A13A00).
    static constexpr float kMaxFrequency = 12000.0f / kAkFramesPerTick;

    switch (m_Kind)
    {
    case Kind::Lfo:
    {
        m_Lfo.m_Depth = GetFloat(AkModulatorPropId_LfoDepth, 1.0f) * kPercent;
        m_Lfo.m_Frequency = GetFloat(AkModulatorPropId_LfoFrequency, 1.0f);
        m_Lfo.m_Smoothing = GetFloat(AkModulatorPropId_LfoSmoothing, 0.0f) * kPercent;
        m_Lfo.m_Waveform = static_cast<AkLfoSettings::Waveform>(GetInt(AkModulatorPropId_LfoWaveform, 0));

        const bool IsKnown = m_Lfo.m_Waveform == AkLfoSettings::Waveform::Sine || m_Lfo.m_Waveform == AkLfoSettings::Waveform::Random;
        const bool IsPlain = GetFloat(AkModulatorPropId_LfoAttack, 1.0f) == 0.0f && GetFloat(AkModulatorPropId_LfoPhase, 0.0f) == 0.0f;

        if (!IsKnown || !IsPlain || m_Lfo.m_Frequency > kMaxFrequency)
        {
            capgras::NotBuilt(0x1409E6F50, "a slow wave of another shape, one that swells up, or a fast one");
        }

        break;
    }
    case Kind::Envelope:
        m_Envelope.m_AttackFrames = SecondsToFrames(GetFloat(AkModulatorPropId_EnvelopeAttack, 100.0f));
        m_Envelope.m_AttackCurve = GetFloat(AkModulatorPropId_EnvelopeAttackCurve, 0.5f) * kPercent;
        m_Envelope.m_DecayFrames = SecondsToFrames(GetFloat(AkModulatorPropId_EnvelopeDecay, 200.0f));
        m_Envelope.m_Sustain = GetFloat(AkModulatorPropId_EnvelopeSustain, 0.3f) * kPercent;

        if (GetFloat(AkModulatorPropId_EnvelopeSustainTime, -1.0f) >= 0.0f)
        {
            capgras::NotBuilt(0x1409E0920, "an envelope that ends by itself");
        }

        break;
    case Kind::Time:
        m_Time.m_DurationFrames = SecondsToFrames(GetFloat(AkModulatorPropId_TimeDuration, 10.0f));

        if (GetInt(AkModulatorPropId_StopsPlayback, 1) != 0 || GetInt(AkModulatorPropId_TimeLoops, 1) != 1 ||
            GetFloat(AkModulatorPropId_TimeRate, 1.0f) != 1.0f || GetFloat(AkModulatorPropId_TimeDelay, 0.0f) != 0.0f)
        {
            capgras::NotBuilt(0x1409E4E40, "a time modulator that repeats, waits, runs at another speed or ends its sounds");
        }

        break;
    }

    return Record.IsAtEnd();
}

// ---- One that is running ---------------------------------------------------------------------------------------------------------

std::shared_ptr<CAkModulatorCtx> CAkModulatorCtx::Create(const CAkModulator& Modulator)
{
    switch (Modulator.GetKind())
    {
    case CAkModulator::Kind::Lfo:
        return std::make_shared<CAkLfoCtx>(Modulator.GetLfo());
    case CAkModulator::Kind::Envelope:
        return std::make_shared<CAkEnvelopeCtx>(Modulator.GetEnvelope(), Modulator.MovesGain());
    case CAkModulator::Kind::Time:
        return std::make_shared<CAkTimeCtx>(Modulator.GetTime());
    }

    return nullptr;
}

void CAkModulatorCtx::Start(uint32_t StartFrame)
{
    m_StartFrame = StartFrame;
    m_Elapsed = 0;
    OnStart();
}

void CAkModulatorCtx::Move(void)
{
    const uint32_t Start = m_Elapsed;
    m_Last = m_Value;
    m_Elapsed += kAkFramesPerTick;
    OnMove(Start);
}

void CAkModulatorCtx::Hold(void)
{
    m_Last = m_Value;
    m_Peak = m_Value;
    m_Samples.clear();
}

// ---- Slow waves ------------------------------------------------------------------------------------------------------------------

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kTurn = 2.0f * kPi; // of a sine

/** @brief Half the sine of an angle up to a quarter turn. 0x1409E6F50 (read), with its polynomial. */
static float HalfSine(float Angle) noexcept
{
    const float Square = Angle * Angle;

    return (((0.0041531627f - Square * 0.00009181827f) * Square - 0.08332414f) * Square + 0.4999983f) * Angle;
}

static uint64_t GetNextSeed(uint64_t Seed) noexcept
{
    static constexpr uint64_t kMultiplier = 0x5851F42D4C957F2D; // as AkRandomBits

    return Seed * kMultiplier + 1;
}

/** @brief 0x1409E1110 and 0x1409E3740 (read). */
void CAkLfoCtx::OnStart(void)
{
    static constexpr double kNyquist = kAkSampleRate / 2.0;

    // The smoothing is a filter of one pole, from open to as low as the wave itself. Retail lays it out for one value per frame and then
    // uses it once per tick: a wave this slow is smoothed a thousand times more than the setting says.
    m_InputFactor = 1.0f;
    m_FeedbackFactor = 0.0f;

    if (m_Settings.m_Smoothing != 0.0f)
    {
        const double Octaves = std::log(kNyquist / std::min(double{ m_Settings.m_Frequency }, double{ kAkSampleRate }));
        const double Cutoff = std::exp(-(Octaves * m_Settings.m_Smoothing)); // 1: half the sample rate
        const double Term = 2.0 - std::cos(Cutoff * std::numbers::pi);
        m_FeedbackFactor = static_cast<float>(std::sqrt(Term * Term - 1.0) - Term);
        m_InputFactor = m_FeedbackFactor + 1.0f;
    }

    const bool IsSine = m_Settings.m_Waveform == AkLfoSettings::Waveform::Sine;
    m_PhaseStep = m_Settings.m_Frequency / static_cast<float>(kAkSampleRate) * (IsSine ? kTurn : 1.0f);
    m_Phase = 0.0f;
    m_Smoothed = 0.0f;
    m_Seed = GetNextSeed(AkRandomBits());
}

float CAkLfoCtx::MakeSample(void) noexcept
{
    static constexpr float kRandomStep = 0x1p-31f;
    static constexpr uint32_t kUnusedBits = 33;

    if (m_Settings.m_Waveform == AkLfoSettings::Waveform::Random)
    {
        for (; m_Phase >= 1.0f; m_Phase -= 1.0f)
        {
            m_Seed = GetNextSeed(m_Seed);
        }

        const float Random = static_cast<float>(static_cast<int32_t>(m_Seed >> kUnusedBits)) * kRandomStep;
        m_Smoothed = Random * m_Settings.m_Depth * m_InputFactor - m_Smoothed * m_FeedbackFactor;
        m_Phase += m_PhaseStep;

        return m_Smoothed;
    }

    // Four quarters: up, back, down, back. Which one it is depends on where the step begins.
    const float Before = m_Phase;
    m_Phase += m_PhaseStep;
    float Height = 0.5f;

    if (Before < kPi)
    {
        Height += HalfSine(Before < kPi / 2.0f ? m_Phase : kPi - m_Phase);
    }
    else
    {
        Height -= HalfSine(Before < 1.5f * kPi ? m_Phase - kPi : kTurn - m_Phase);
    }

    const float Sample = Height * m_Settings.m_Depth;
    m_Phase = std::fmod(m_Phase, kTurn);

    return Sample;
}

void CAkLfoCtx::OnMove(uint32_t)
{
    // Only the last frame of the tick is worked out.
    m_Phase += static_cast<float>(kAkFramesPerTick - 1) * m_PhaseStep;

    if (m_Settings.m_Waveform == AkLfoSettings::Waveform::Sine)
    {
        m_Phase = std::fmod(m_Phase, kTurn);
    }

    m_Value = MakeSample();
    m_Peak = m_Value;
}

// ---- Envelopes -------------------------------------------------------------------------------------------------------------------

CAkEnvelopeCtx::CAkEnvelopeCtx(const AkEnvelopeSettings& Settings, bool MovesGain) noexcept
    // 0x140A139B0: one whose attack or decay is over in less than two ticks needs a value for every frame.
    : m_Settings(Settings), m_bHasSamples(MovesGain && std::min(Settings.m_AttackFrames, Settings.m_DecayFrames) < 2 * kAkFramesPerTick)
{
}

void CAkEnvelopeCtx::OnStart(void)
{
    // One that is set off again goes on from where it is. How far that is up the attack, retail takes from the tick before the last one.
    m_StartValue = std::clamp(m_Last, 0.0f, 1.0f);

    if (m_StartValue != 0.0f)
    {
        m_StartFrame = 0;
    }

    if (m_Settings.m_AttackFrames == 0)
    {
        m_StartValue = m_Settings.m_DecayFrames == 0 ? m_Settings.m_Sustain : 1.0f;
    }
}

void CAkEnvelopeCtx::OnMove(uint32_t Start)
{
    // With a value for every frame, retail works in groups of four frames, and every length is a whole number of them.
    static constexpr uint32_t kGroup = 4;
    const auto Round = [this](uint32_t Frames) { return m_bHasSamples ? (Frames + kGroup / 2) & ~(kGroup - 1) : Frames; };

    const float Curve = m_Settings.m_AttackCurve;
    const uint32_t Half = Round(m_Settings.m_AttackFrames / 2);
    const uint32_t Decay = Round(m_Settings.m_DecayFrames);
    const uint32_t Delay = m_StartFrame & ~(kGroup - 1);
    uint32_t Position = Start;

    // From where it was, the attack is not gone through from its beginning.
    if (m_StartValue > 0.0f)
    {
        const bool IsInSecondHalf = m_StartValue >= Curve || Curve <= 0.0f;
        const float Height = IsInSecondHalf ? 1.0f - Curve : Curve;
        const float Share = Height > 0.0f ? (m_StartValue - (IsInSecondHalf ? Curve : 0.0f)) / Height : 0.0f;
        Position += Round((IsInSecondHalf ? Half : 0) + static_cast<uint32_t>(Share * static_cast<float>(Half)));
    }

    struct Ramp
    {
        uint32_t m_End;
        float m_Slope;
    };

    const auto GetSlope = [](float Height, uint32_t Frames) { return Frames != 0 ? Height / static_cast<float>(Frames) : 0.0f; };
    const Ramp Ramps[] = {
        { Delay + Half, GetSlope(Curve, Half) },
        { Delay + 2 * Half, GetSlope(1.0f - Curve, Half) },
        { Delay + 2 * Half + Decay, GetSlope(m_Settings.m_Sustain - 1.0f, Decay) },
    };

    float Value = Position != 0 ? m_Last : m_StartValue;
    uint32_t Left = kAkFramesPerTick;
    m_Peak = m_StartValue;
    m_Samples.clear();

    if (Position < Delay)
    {
        const uint32_t Count = std::min(Left, Delay - Position);
        m_Samples.resize(m_bHasSamples ? Count : 0, 0.0f);
        Position += Count;
        Left -= Count;
    }

    for (const Ramp& Step : Ramps)
    {
        if (Position >= Step.m_End || Left == 0)
        {
            continue;
        }

        const uint32_t Count = std::min(Left, Step.m_End - Position);
        float End = static_cast<float>(Count) * Step.m_Slope + Value;

        if (m_bHasSamples)
        {
            // Four at a time, and each four from the four before them.
            float Group[kGroup] = { Value, Value + Step.m_Slope, Value + (Step.m_Slope + Step.m_Slope), Value + Step.m_Slope * 3.0f };

            for (uint32_t Frame = 0; Frame < Count; Frame += kGroup)
            {
                for (float& Sample : Group)
                {
                    m_Samples.push_back(Sample);
                    Sample += Step.m_Slope * static_cast<float>(kGroup);
                }
            }

            End = std::clamp(Group[0], 0.0f, 1.0f);
        }

        m_Peak = std::max({ End, Value, m_Peak });
        Value = End;
        Position += Count;
        Left -= Count;
    }

    if (Left != 0)
    {
        Value = m_Settings.m_Sustain;
        m_Samples.resize(m_bHasSamples ? kAkFramesPerTick : 0, Value);
        m_Peak = std::max(Value, m_Peak);
    }

    m_Value = Value;
}

// ---- Time ------------------------------------------------------------------------------------------------------------------------

void CAkTimeCtx::OnMove(uint32_t Start)
{
    // In its first tick no time has passed yet.
    m_Value = static_cast<float>(std::min(Start, m_Settings.m_DurationFrames) / static_cast<double>(kAkSampleRate));
    m_Peak = m_Value;
}

// ---- What a sound has ------------------------------------------------------------------------------------------------------------

void AkSoundModulation::AddGain(std::shared_ptr<CAkModulatorCtx> Ctx, const AkRtpcSubscription& Curve)
{
    if (Curve.m_Points.size() < 2)
    {
        return;
    }

    // Retail takes the line through the first two points, whatever shape the curve has. In the game all are lines.
    const AkRtpcPoint& First = Curve.m_Points[0];
    const AkRtpcPoint& Second = Curve.m_Points[1];
    const float FirstGain = AkDecibelsToGain(Curve.Evaluate(First.m_From));
    const float SecondGain = AkDecibelsToGain(Curve.Evaluate(Second.m_From));
    const float Slope = (SecondGain - FirstGain) / (Second.m_From - First.m_From);

    m_Gains.push_back({ std::move(Ctx), FirstGain - First.m_From * Slope, Slope });
}

CAkModulatorCtx* AkSoundModulation::Find(uint32_t ModulatorId) const noexcept
{
    const auto IsIt = [ModulatorId](const auto& Entry) { return Entry.first == ModulatorId; };
    const auto Found = std::find_if(m_Contexts.begin(), m_Contexts.end(), IsIt);

    return Found != m_Contexts.end() ? Found->second.get() : nullptr;
}

float AkSoundModulation::GetValue(uint32_t ModulatorId) const noexcept
{
    const CAkModulatorCtx* Ctx = Find(ModulatorId);

    return Ctx != nullptr ? Ctx->GetValue() : 0.0f;
}

float AkSoundModulation::GetPeakGain(void) const noexcept
{
    float Product = 1.0f;

    for (const Gain& Factor : m_Gains)
    {
        Product *= Factor.m_Offset + Factor.m_Scale * Factor.m_Ctx->GetPeak();
    }

    return Product;
}

void AkSoundModulation::ApplyGains(float* Samples, uint32_t ChannelCount, uint32_t StartFrame, uint32_t FrameCount) const noexcept
{
    for (const Gain& Factor : m_Gains)
    {
        const std::vector<float>& Values = Factor.m_Ctx->GetSamples();
        const float First = Factor.m_Offset + Factor.m_Scale * Factor.m_Ctx->GetLast();
        const float Last = Factor.m_Offset + Factor.m_Scale * Factor.m_Ctx->GetValue();
        const float Step = (Last - First) / static_cast<float>(kAkFramesPerTick);

        for (uint32_t Index = 0; Index < FrameCount; ++Index)
        {
            const uint32_t Frame = StartFrame + Index;
            const float Now = Values.empty() ? First + Step * static_cast<float>(Frame) : Factor.m_Offset + Factor.m_Scale * Values[Frame];

            for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
            {
                Samples[size_t{ Index } * ChannelCount + Channel] *= Now;
            }
        }
    }
}

void AkSoundModulation::Want(void) const noexcept
{
    for (const auto& Entry : m_Contexts)
    {
        Entry.second->Want();
    }
}

// ---- All of them -----------------------------------------------------------------------------------------------------------------

std::shared_ptr<CAkModulatorCtx> CAkModulatorMgr::Start(const CAkModulator& Modulator, const Trigger& Cause)
{
    const AkModulatorScope Scope = Modulator.GetScope();
    const Key Owner(Modulator.GetId(), Scope < AkModulatorScope::Global ? Cause.m_ObjectId : 0,
                    Scope < AkModulatorScope::GameObject ? Cause.m_PlayingId : 0,
                    Scope < AkModulatorScope::Note ? Cause.m_SoundNumber : 0);
    const auto Found = m_Contexts.find(Owner);

    if (Found != m_Contexts.end())
    {
        // Only an envelope is set off again by the next sound that shares it (slot 8).
        if (Cause.m_bIsFirst && Modulator.GetKind() == CAkModulator::Kind::Envelope)
        {
            Found->second.m_Ctx->Start(Cause.m_StartFrame);
        }

        return Found->second.m_Ctx;
    }

    if (Scope != AkModulatorScope::Voice && !Cause.m_bIsFirst)
    {
        return nullptr;
    }

    std::shared_ptr<CAkModulatorCtx> Ctx = CAkModulatorCtx::Create(Modulator);
    Ctx->Start(Cause.m_StartFrame);
    m_Contexts.emplace(Owner, Running{ Ctx, Scope });

    return Ctx;
}

void CAkModulatorMgr::Move(void)
{
    // A sound that follows another one in the same step has taken its share by now.
    std::erase_if(m_Contexts,
                  [](const auto& Entry)
                  { return Entry.second.m_Scope <= AkModulatorScope::Note && Entry.second.m_Ctx.use_count() == 1; });

    for (auto& [Owner, Entry] : m_Contexts)
    {
        const bool IsWanted = Entry.m_Ctx->TakeWanted();
        Entry.m_Scope == AkModulatorScope::Global || IsWanted ? Entry.m_Ctx->Move() : Entry.m_Ctx->Hold();
    }
}
