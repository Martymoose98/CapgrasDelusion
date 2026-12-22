#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of pfx_feedback_blur_p, by its reflection. */
struct CbFeedbackBlurParam
{
    float m_ThisShare = 1.0f;
    float m_LastShare = 0.0f;
    float m_Padding08[2] = {};
};

/**
 * @brief The last picture shines through this one, and with it all before: what moves leaves a trail. Code of the game asks for it when the
 * camera moves fast, and for the way from one picture to another. Class name from RTTI.
 */
class FeedbackBlurPass final : public PfxPassBase<1, 1>
{
public:
    FeedbackBlurPass(void) noexcept : PfxPassBase({ PfxSlot::Color }, { PfxSlot::Color }) {}

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408F8FA0 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408F92E0 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1408F8F40 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1408F8EF0 (read)

private:
    static constexpr uint32_t kHistoryCount = PassConstants<CbFeedbackBlurParam>::kFramesInFlight;

    /** @brief This picture into both: when it has just been switched on there is no last one. */
    bool ResetHistory(PfxSystem& Owner, rhi::CommandList& Commands);

    rs::ScreenProgram m_Program;
    rs::ScreenProgram m_Copy;
    PassConstants<CbFeedbackBlurParam> m_Constants;
    std::array<PictureTarget, kHistoryCount> m_History;            // +0xD0: written in turn
    std::array<rhi::RefPtr<rhi::DrawLump>, kHistoryCount> m_Lumps; // the output with a history: kept until the frame has been replayed
};

} // namespace tp::gx
