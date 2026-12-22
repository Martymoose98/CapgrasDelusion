#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of pfx_light_streak_p and _high_p, by their reflection. */
struct CbLightStreak
{
    static constexpr uint32_t kSampleCount = 8; // the first shader reads four of them

    float m_Before[kSampleCount][4] = {}; // a way in parts of the picture, and a weight
    float m_Behind[kSampleCount][4] = {}; // the same to the other side
    float m_Colors[kSampleCount][4] = {};
    float m_Exposure = 0.0f;
    float m_Padding184[3] = {};
};

static_assert(sizeof(CbLightStreak) == 400);

/**
 * @brief Coloured lines through what is very bright, like a star. Each line is drawn by itself, in some passes with steps four times
 * longer every time. Class name from RTTI (vtable 0x140D0A278).
 */
class LightStreakPass final : public PfxPassBase<3, 1>
{
public:
    static constexpr uint32_t kMostLines = 4;
    static constexpr uint32_t kMostPasses = 4;

    /** @brief 0x1408FA720 (read). It does not look at the first one. */
    LightStreakPass(void) noexcept : PfxPassBase({ PfxSlot::ColorBeforeBloom, PfxSlot::Color, PfxSlot::Brightness }, { PfxSlot::Color }) {}

    bool Initialize(PfxSystem& Owner) override; // 0x1408FAAA0 (read)

    /** @brief 0x1408FACB0: only its beginning is read; what it draws and with which numbers is measured, by running it in an emulator. */
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override;
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1408FAA40 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1408FAA00 (read)

    static uint32_t GetEndCount(const LightStreakSetting& Setting) noexcept;
    static uint32_t GetPassCount(const LightStreakSetting& Setting) noexcept;

    /** @brief One pass of one line, over a picture of this size. */
    static CbLightStreak MakeConstants(const LightStreakSetting& Setting, uint32_t Line, uint32_t Pass, uint32_t Width,
                                       uint32_t Height) noexcept;

private:
    rs::ScreenProgram m_Streak;                                                     // +0x88
    rs::ScreenProgram m_Combine;                                                    // +0xA0
    rs::ScreenProgram m_Composite;                                                  // +0xB8
    rs::ScreenProgram m_StreakHigh;                                                 // +0xD0
    rs::ScreenProgram m_Enlarge;                                                    // +0xE8
    std::array<PassConstants<CbLightStreak>, kMostLines * kMostPasses> m_Constants; // +0x100, 32 of them there
};

} // namespace tp::gx
