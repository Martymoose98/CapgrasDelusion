#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of the pfx_taa shaders, by their reflection. */
struct CbTaa
{
    float m_Gamma = 0.0f;
    float m_LerpFactor = 0.0f;
    float m_TextureSize[2] = {};
    float m_InverseTextureSize[2] = {};
    float m_Padding18[2] = {};
};

/**
 * @brief Smooths the picture over time. A colour of the last picture is brought into the range of the colours round the pixel in this one,
 * and the two are mixed. The game always has quality 0, which looks for the last colour at the same place: it does not follow what moves.
 * Class name from RTTI.
 */
class TaaPass final : public PfxPassBase<2, 1>
{
public:
    TaaPass(void) noexcept : PfxPassBase({ PfxSlot::Color, PfxSlot::Velocity }, { PfxSlot::Color }) {} // 0x1408F3970 (read)

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408F3E80 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408F4130 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1408F3E20 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1408F3DD0 (read)

private:
    static constexpr uint32_t kQualityCount = 4;
    static constexpr uint32_t kHistoryCount = PassConstants<CbTaa>::kFramesInFlight;

    /** @brief The picture as it is into both, for when there is no last one. Retail can also be asked for it (+436); by whom is not read. */
    bool ResetHistory(PfxSystem& Owner, rhi::CommandList& Commands);

    std::array<rs::ScreenProgram, kQualityCount> m_Programs;
    rs::ScreenProgram m_Copy;
    PassConstants<CbTaa> m_Constants;
    std::array<PictureTarget, kHistoryCount> m_History;            // +440 and +504: written in turn
    std::array<rhi::RefPtr<rhi::DrawLump>, kHistoryCount> m_Lumps; // the output with a history: kept until the frame has been replayed
};

} // namespace tp::gx
