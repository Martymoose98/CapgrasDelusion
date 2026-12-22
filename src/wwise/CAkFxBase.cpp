#include "wwise/CAkFxBase.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkCompressorFX.h"
#include "wwise/CAkDelayFX.h"
#include "wwise/CAkFDNReverbFX.h"
#include "wwise/CAkGuitarDistortionFX.h"
#include "wwise/CAkMeterFX.h"
#include "wwise/CAkParameterEQFX.h"
#include "wwise/CAkPeakLimiterFX.h"
#include "wwise/CAkRTPCMgr.h"
#include "wwise/CAkRoomVerbFX.h"
#include "wwise/CAkTransition.h"

bool CAkFxBase::SetInitialValues(AkRecordReader& Record)
{
    m_PluginId = Record.Read<uint32_t>();
    m_Settings.resize(Record.ReadCount<uint32_t>(1));

    for (uint8_t& Byte : m_Settings)
    {
        Byte = Record.Read<uint8_t>();
    }

    static constexpr size_t kFileSize = sizeof(uint8_t) + sizeof(uint32_t);
    Record.Skip(uint64_t{ Record.ReadCount<uint8_t>(kFileSize) } * kFileSize);
    m_Rtpcs = ReadRtpcList(Record);

    return Record.IsFine();
}

/** @brief A tone of one channel; without loudness, silence. */
class AkToneReader final : public AkSampleReader
{
public:
    AkToneReader(double Frequency, float Gain, uint64_t FrameCount) noexcept : m_Frequency(Frequency), m_Gain(Gain)
    {
        m_Format.m_ChannelCount = 1;
        m_Format.m_SampleRate = kAkSampleRate;
        m_Format.m_FrameCount = FrameCount;
        m_Format.m_LoopEnd = FrameCount;
    }

    const AkMediaFormat& GetFormat(void) const noexcept override { return m_Format; }
    void Seek(uint64_t Frame) override { m_Position = std::min(Frame, m_Format.m_FrameCount); }

    uint32_t Read(float* Output, uint32_t FrameCount) override
    {
        const auto Count = static_cast<uint32_t>(std::min<uint64_t>(FrameCount, m_Format.m_FrameCount - m_Position));

        for (uint32_t Frame = 0; Frame < Count; ++Frame, ++m_Position)
        {
            const double Turns = m_Frequency * static_cast<double>(m_Position) / kAkSampleRate;
            Output[Frame] = m_Gain != 0.0f ? m_Gain * static_cast<float>(std::sin(2.0 * std::numbers::pi * Turns)) : 0.0f;
        }

        return Count;
    }

private:
    AkMediaFormat m_Format;
    double m_Frequency;
    float m_Gain;
    uint64_t m_Position = 0;
};

class AkToneMedia final : public AkMedia
{
public:
    AkToneMedia(double Frequency, float Gain, float Seconds) noexcept
        : m_Frequency(Frequency), m_Gain(Gain), m_FrameCount(static_cast<uint64_t>(std::max(Seconds, 0.0f) * kAkSampleRate))
    {
        SetReady();
    }

    std::unique_ptr<AkSampleReader> Open(void) const override { return std::make_unique<AkToneReader>(m_Frequency, m_Gain, m_FrameCount); }

private:
    double m_Frequency;
    float m_Gain;
    uint64_t m_FrameCount;
};

std::shared_ptr<const AkMedia> CAkFxBase::CreateSource(const CAkRTPCMgr& Values, uint32_t Tick) const
{
    AkRecordReader Settings(m_Settings);

    const auto Follow = [this, &Values, Tick](uint32_t ParamId, float Setting)
    {
        for (const AkRtpcSubscription& Curve : m_Rtpcs)
        {
            Setting = Curve.m_ParamId == ParamId ? Curve.Evaluate(Values.GetValue(Curve.m_RtpcId, kAkInvalidGameObject, Tick)) : Setting;
        }

        return Setting;
    };

    if (m_PluginId == AkSourcePlugin_Silence)
    {
        // Its length, and how much shorter or longer it may be. 0x140A5FFD0 (read).
        static constexpr uint32_t kDurationParam = 0;
        const float Seconds = Follow(kDurationParam, Settings.Read<float>());
        const float Shorter = Settings.Read<float>();
        const float Longer = Settings.Read<float>();

        return std::make_shared<AkToneMedia>(0.0, 0.0f, Seconds + Shorter + static_cast<float>(AkRandom() * (Longer - Shorter)));
    }

    if (m_PluginId == AkSourcePlugin_Sine)
    {
        // The order of the settings is measured: they are plain in the game's banks.
        const float Frequency = Settings.Read<float>();
        const float GainDb = Settings.Read<float>();
        const float Seconds = Settings.Read<float>();

        return std::make_shared<AkToneMedia>(Frequency, AkDecibelsToGain(GainDb), Seconds);
    }

    capgras::NotBuilt(0x1409C5650, "sounds made by another plug-in than sine and silence");

    return nullptr;
}

// ---- Effects ---------------------------------------------------------------------------------------------------------------------

/**
 * @brief An effect some of whose settings follow values of the game: it gets them before every block. Ours: retail tells the settings when
 * a value changes (0x1409F0DE0).
 */
class CAkFollowingEffect final : public CAkEffect
{
public:
    CAkFollowingEffect(std::unique_ptr<CAkEffect> Effect, const std::vector<AkRtpcSubscription>& Rtpcs, const AkEffectContext& Context)
        : m_Effect(std::move(Effect)), m_Rtpcs(Rtpcs), m_Context(Context)
    {
        Follow();
    }

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override { return m_Effect->SetParamsBlock(Bytes); }
    void SetParam(uint16_t ParamId, float Value) override { m_Effect->SetParam(ParamId, Value); }
    void Init(uint32_t ChannelCount, uint32_t SampleRate) override { m_Effect->Init(ChannelCount, SampleRate); }

    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override
    {
        Follow();

        return m_Effect->Execute(Channels, FrameCount, HasInput);
    }

private:
    void Follow(void)
    {
        for (const AkRtpcSubscription& Curve : m_Rtpcs)
        {
            const float Value = m_Context.m_Values.GetValue(Curve.m_RtpcId, kAkInvalidGameObject, m_Context.m_Tick);
            m_Effect->SetParam(static_cast<uint16_t>(Curve.m_ParamId), Curve.Evaluate(Value));
        }
    }

    std::unique_ptr<CAkEffect> m_Effect;
    const std::vector<AkRtpcSubscription>& m_Rtpcs;
    AkEffectContext m_Context;
};

static std::unique_ptr<CAkEffect> MakeEffect(uint32_t PluginId, const AkEffectContext& Context)
{
    switch (PluginId)
    {
    case AkEffectPlugin_ParametricEq:
        return std::make_unique<CAkParameterEQFX>();
    case AkEffectPlugin_Delay:
        return std::make_unique<CAkDelayFX>();
    case AkEffectPlugin_Compressor:
        return std::make_unique<CAkCompressorFX>();
    case AkEffectPlugin_PeakLimiter:
        return std::make_unique<CAkPeakLimiterFX>();
    case AkEffectPlugin_MatrixReverb:
        return std::make_unique<CAkFDNReverbFX>();
    case AkEffectPlugin_RoomVerb:
        return std::make_unique<CAkRoomVerbFX>(Context.m_Patterns);
    case AkEffectPlugin_GuitarDistortion:
        return std::make_unique<CAkGuitarDistortionFX>();
    case AkEffectPlugin_Meter:
    {
        const auto SetValue = [Context](uint32_t ValueId, float Value)
        {
            Context.m_Values.SetValue(ValueId, kAkInvalidGameObject, AkValueMeaning::Independent, Value, 0, AkCurveInterpolation::Linear,
                                      Context.m_Tick);
        };

        return std::make_unique<CAkMeterFX>(SetValue);
    }
    default:
        return nullptr;
    }
}

std::unique_ptr<CAkEffect> CAkFxBase::CreateEffect(const AkEffectContext& Context) const
{
    std::unique_ptr<CAkEffect> Effect = MakeEffect(m_PluginId, Context);

    if (!Effect || !Effect->SetParamsBlock(m_Settings))
    {
        capgras::Log("effect %08X: no plug-in %08X, or not with these settings", GetId(), m_PluginId);
        return nullptr;
    }

    if (m_Rtpcs.empty())
    {
        return Effect;
    }

    return std::make_unique<CAkFollowingEffect>(std::move(Effect), m_Rtpcs, Context);
}
