#pragma once

#include <functional>
#include <utility>

#include "wwise/CAkEffect.h"

/**
 * @brief Changes nothing, but measures how loud it is and gives that to a value of the game, in decibels. After Wwise's class of that name
 * (0x140A44410, read).
 *
 * The settings, 27 bytes: `f32` attack and `f32` release, the seconds for 10 dB, `f32` lowest and `f32` highest value, `f32` hold in
 * seconds, `u8` 0 for the peak or 1 for the mean (AkMeterMode), `u8` 1 for a value of the object alone, `u8` counts the volumes behind it
 * too, `u32` the value's number (0x140A44A20, read).
 *
 * Differs from retail on purpose: there one manager for all meters sets the values once per tick (0x140A44A90). Where several meters have
 * the same number, it takes the loudest peak, or the mean of the means' powers. Ours tell their own value, and whoever listens has to put
 * them together.
 */
class CAkMeterFX final : public CAkEffect
{
public:
    /** @brief The value's number and the value. Is still called when the effect goes: with the lowest value, as in retail. */
    using SetValueFunction = std::function<void(uint32_t ParamId, float Value)>;

    enum class Mode : uint8_t
    {
        Peak = 0,
        Rms = 1,
    };

    enum Param : uint16_t
    {
        Param_Attack = 0,
        Param_Release = 1,
        Param_Mode = 2,
        Param_Min = 4,
        Param_Max = 5,
        Param_Hold = 6,
    };

    explicit CAkMeterFX(SetValueFunction SetValue) : m_SetValue(std::move(SetValue)) {}
    ~CAkMeterFX(void) override;

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override;

    /** @brief 0x140A448D0 (read). */
    void SetParam(uint16_t ParamId, float Value) override;

    /** @brief 0x140A44640 and 0x140A44710 (read). */
    void Init(uint32_t ChannelCount, uint32_t SampleRate) override;

    /** @brief 0x140A44460 (read). Goes on until the value has fallen to the lowest one. */
    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override;

private:
    static constexpr uint32_t kSlotCount = 8;

    /** @brief 0x140A44010 (read). */
    float MeasureDb(std::span<float* const> Channels, uint32_t FrameCount) const noexcept;

    /** @brief Lets the value follow what was measured. 0x140A43B80 (read). */
    void Follow(float LevelDb, uint32_t FrameCount) noexcept;

    /** @brief The hold time is over: the loudest of what came in the meantime takes the place of the peak. */
    void EndHold(float LevelDb) noexcept;

    void TellValue(float ValueDb) const;

    SetValueFunction m_SetValue;
    float m_Attack = 0.0f;
    float m_Release = 0.1f;
    float m_MinDb = -48.0f;
    float m_MaxDb = 6.0f;
    float m_Hold = 0.0f;
    Mode m_Mode = Mode::Peak;
    uint32_t m_ParamId = 0;

    float m_SampleRate = 0.0f;
    float m_HoldTime = 0.0f;          // since the peak
    float m_PeakDb = 0.0f;            // what is held
    float m_ValueDb = 0.0f;           // what is told
    float m_SlotsDb[kSlotCount] = {}; // the loudest in each eighth of the hold time
};
