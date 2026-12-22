#include "wwise/CAkMeterFX.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "capgras/Log.h"
#include "wwise/AkFastMath.h"
#include "wwise/AkRecordReader.h"

CAkMeterFX::~CAkMeterFX(void)
{
    if (m_SampleRate != 0.0f)
    {
        TellValue(m_MinDb);
    }
}

bool CAkMeterFX::SetParamsBlock(std::span<const uint8_t> Bytes)
{
    AkRecordReader Record(Bytes);
    m_Attack = Record.Read<float>();
    m_Release = Record.Read<float>();
    m_MinDb = Record.Read<float>();
    m_MaxDb = Record.Read<float>();
    m_Hold = Record.Read<float>();
    m_Mode = Record.Read<uint8_t>() == static_cast<uint8_t>(Mode::Peak) ? Mode::Peak : Mode::Rms;
    const bool IsOfObject = Record.Read<uint8_t>() != 0;
    const bool HasVolumesBehind = Record.Read<uint8_t>() != 0;
    m_ParamId = Record.Read<uint32_t>();

    if (IsOfObject)
    {
        capgras::NotBuilt(0x140A44460, "a meter that sets the value of one game object; it sets the one for all");
    }

    if (HasVolumesBehind)
    {
        capgras::NotBuilt(0x140A44460, "a meter that counts the volumes behind it");
    }

    return Record.IsFine();
}

void CAkMeterFX::SetParam(uint16_t ParamId, float Value)
{
    static constexpr float kLongestSeconds = 10.0f;
    static constexpr float kLowestDb = -93.3f;
    static constexpr float kHighestDb = 12.0f;

    switch (ParamId)
    {
    case Param_Attack:
        m_Attack = std::clamp(Value, 0.0f, kLongestSeconds);
        break;

    case Param_Release:
        m_Release = std::clamp(Value, 0.0f, kLongestSeconds);
        break;

    case Param_Mode:
        m_Mode = Value == static_cast<float>(Mode::Peak) ? Mode::Peak : Mode::Rms;
        break;

    case Param_Min:
        m_MinDb = std::clamp(Value, kLowestDb, 0.0f);
        break;

    case Param_Max:
        m_MaxDb = std::clamp(Value, kLowestDb, kHighestDb);
        break;

    case Param_Hold:
        m_Hold = std::clamp(Value, 0.0f, kLongestSeconds);
        break;

    default:
        break;
    }
}

void CAkMeterFX::Init(uint32_t /*ChannelCount*/, uint32_t SampleRate)
{
    m_SampleRate = static_cast<float>(SampleRate);
    m_HoldTime = 0.0f;
    m_PeakDb = m_MinDb;
    m_ValueDb = m_MinDb;
    std::fill(std::begin(m_SlotsDb), std::end(m_SlotsDb), m_MinDb);

    TellValue(m_ValueDb);
}

float CAkMeterFX::MeasureDb(std::span<float* const> Channels, uint32_t FrameCount) const noexcept
{
    static constexpr float kSilenceDb = -200.0f;
    static constexpr float kDecibelsPerDecade = 20.0f;

    float Loudest = 0.0f;

    for (const float* const Samples : Channels)
    {
        float Level = 0.0f;

        if (m_Mode == Mode::Peak)
        {
            for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
            {
                Level = std::max(Level, std::abs(Samples[Frame]));
            }
        }
        else
        {
            for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
            {
                Level += Samples[Frame] * Samples[Frame];
            }

            Level = std::sqrt(Level / static_cast<float>(FrameCount));
        }

        Loudest = std::max(Loudest, Level);
    }

    const float LevelDb = Loudest > 0.0f ? std::log10(Loudest) * kDecibelsPerDecade : kSilenceDb;

    return std::min(std::max(LevelDb, m_MinDb), m_MaxDb);
}

void CAkMeterFX::EndHold(float LevelDb) noexcept
{
    static constexpr float kPartOfHold = 1.0f / static_cast<float>(kSlotCount + 1);

    // The latest of the loudest: what came before it is forgotten, what came after it moves to the front.
    uint32_t Loudest = kSlotCount;
    float PeakDb = LevelDb;

    for (uint32_t Slot = 0; Slot < kSlotCount; ++Slot)
    {
        if (m_SlotsDb[Slot] >= PeakDb)
        {
            PeakDb = m_SlotsDb[Slot];
            Loudest = Slot;
        }
    }

    const auto Kept = std::copy(std::begin(m_SlotsDb) + std::min(Loudest + 1, kSlotCount), std::end(m_SlotsDb), std::begin(m_SlotsDb));
    std::fill(Kept, std::end(m_SlotsDb), m_MinDb);

    m_HoldTime = static_cast<float>(kSlotCount - Loudest) * (m_Hold * kPartOfHold);
    m_PeakDb = PeakDb;
}

void CAkMeterFX::Follow(float LevelDb, uint32_t FrameCount) noexcept
{
    static constexpr float kDecibelsPerTime = 10.0f; // attack and release are the times for that much

    if (LevelDb > m_ValueDb)
    {
        m_HoldTime = 0.0f;
        std::fill(std::begin(m_SlotsDb), std::end(m_SlotsDb), m_MinDb);

        if (m_Attack != 0.0f)
        {
            const float Rise = static_cast<float>(FrameCount) / (m_SampleRate * m_Attack) * kDecibelsPerTime;
            LevelDb = std::min(Rise + m_ValueDb, LevelDb);
        }

        m_ValueDb = LevelDb;
        m_PeakDb = LevelDb;

        return;
    }

    const float Seconds = static_cast<float>(FrameCount) / m_SampleRate;
    m_HoldTime += Seconds;

    if (m_HoldTime >= m_Hold)
    {
        EndHold(LevelDb);
    }
    else
    {
        const auto Slot = static_cast<uint32_t>(m_HoldTime / m_Hold * static_cast<float>(kSlotCount) + 0.5f);

        if (Slot > 0)
        {
            m_SlotsDb[Slot - 1] = std::max(m_SlotsDb[Slot - 1], LevelDb);
        }

        m_PeakDb = std::max(m_PeakDb, LevelDb);
    }

    m_ValueDb = m_Release == 0.0f ? m_PeakDb : std::max(m_ValueDb - Seconds / m_Release * kDecibelsPerTime, m_PeakDb);
}

void CAkMeterFX::TellValue(float ValueDb) const
{
    static constexpr float kDecadesPerDecibel = 0.05f;

    if (!m_SetValue || m_ParamId == 0)
    {
        return;
    }

    if (m_Mode == Mode::Rms)
    {
        // There and back, as the manager does it to find the mean of several.
        const float Gain = AkFastPow10(ValueDb * kDecadesPerDecibel);
        ValueDb = AkFastSinglePowerToDecibels(Gain * Gain);
    }

    m_SetValue(m_ParamId, ValueDb);
}

bool CAkMeterFX::Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput)
{
    static constexpr std::span<float* const> kNothing = {};

    Follow(MeasureDb(HasInput ? Channels : kNothing, FrameCount), FrameCount);
    TellValue(m_ValueDb);

    return HasInput || m_ValueDb > m_MinDb;
}
