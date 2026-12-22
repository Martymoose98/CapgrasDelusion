#include "wwise/CAkParameterEQFX.h"

#include <algorithm>
#include <iterator>

#include "wwise/AkGain.h"

static constexpr float kGainLimitDb = 24.0f;

/** @brief As the settings of this effect number the filters. 0x140A45540 (read). */
static AkFilterType GetFilterType(uint32_t Setting) noexcept
{
    static constexpr AkFilterType kTypes[] = {
        AkFilterType::LowPass,  AkFilterType::HighPass,  AkFilterType::BandPass, AkFilterType::Notch,
        AkFilterType::LowShelf, AkFilterType::HighShelf, AkFilterType::Peaking,
    };

    return kTypes[std::min<size_t>(Setting, std::size(kTypes) - 1)];
}

bool CAkParameterEQFX::SetParamsBlock(std::span<const uint8_t> Bytes)
{
    AkRecordReader Record(Bytes);

    for (AkEqBand& Band : m_Bands)
    {
        Band.ReadSettings(Record);
    }

    m_OutputLevelDb = Record.Read<float>();
    m_bProcessLfe = Record.Read<uint8_t>() != 0;

    return Record.IsFine();
}

void CAkParameterEQFX::SetParam(uint16_t ParamId, float Value)
{
    if (ParamId < kBandCount * AkEqBand::kParamCount)
    {
        m_Bands[ParamId / AkEqBand::kParamCount].SetParam(ParamId % AkEqBand::kParamCount, Value, kGainLimitDb);
    }
    else if (ParamId == Param_OutputLevel)
    {
        m_OutputLevelDb = std::clamp(Value, -kGainLimitDb, kGainLimitDb);
    }
    else if (ParamId == Param_ProcessLfe)
    {
        m_bProcessLfe = Value != 0.0f;
    }
}

void CAkParameterEQFX::Init(uint32_t ChannelCount, uint32_t SampleRate)
{
    m_SampleRate = static_cast<float>(SampleRate);
    m_LastOutputGain = AkGetOutputGain(m_OutputLevelDb);

    for (AkEqBand& Band : m_Bands)
    {
        Band.Init(ChannelCount);
    }
}

bool CAkParameterEQFX::Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput)
{
    if (!HasInput)
    {
        return false;
    }

    const auto AllChannels = static_cast<uint32_t>(Channels.size());
    const std::span<float* const> Changed = Channels.first(m_bProcessLfe ? AllChannels : AkGetChannelsWithoutLfe(AllChannels));

    for (AkEqBand& Band : m_Bands)
    {
        Band.Process(GetFilterType(Band.GetFilterType()), m_SampleRate, Changed, FrameCount);
    }

    const float OutputGain = AkGetOutputGain(m_OutputLevelDb);
    AkApplyGain(Changed, FrameCount, m_LastOutputGain, OutputGain);
    m_LastOutputGain = OutputGain;

    return true;
}
