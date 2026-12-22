#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of both shaders, by their reflection. */
struct CbDiffusion
{
    static constexpr size_t kSamples = 15; // the pixel itself, seven to one side, and seven to the other

    float m_Offsets[kSamples][2] = {};
    float m_Weights[kSamples] = {};
    float m_BlendFactor = 0.0f;
    float m_PaddingB8[2] = {};
};

static_assert(offsetof(CbDiffusion, m_BlendFactor) == 180 && sizeof(CbDiffusion) == 192);

/**
 * @brief A soft picture over the sharp one, as if through a silk stocking: what is bright glows. Class name from RTTI. Only scenes of the
 * story ask for it.
 */
class DiffusionFilterPass final : public PfxPassBase<1, 1>
{
public:
    DiffusionFilterPass(void) noexcept : PfxPassBase({ PfxSlot::Color }, { PfxSlot::Color }) {}

    bool Initialize(PfxSystem& Owner) override;                          // 0x140905D10 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x140905F00 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x140905C60 (read)

    /** @brief A Gauss curve along one side of a picture. 0x140906300 (read). @param Size of that side; the other one has no offsets */
    static CbDiffusion MakeConstants(uint32_t Size, bool IsDown, float Variance, float BlendFactor) noexcept;

private:
    rs::ScreenProgram m_Across;
    rs::ScreenProgram m_Down;
    std::array<PassConstants<CbDiffusion>, 2> m_Constants; // +0xA0
};

} // namespace tp::gx
