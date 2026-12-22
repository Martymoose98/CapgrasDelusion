#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "libtp/gx/DisplayMapPass.h"
#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/LumaPass.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/**
 * @brief The post effects: a chain of passes, each of which takes the picture that the one before it has made. Class name from RTTI (vtable
 * 0x140CF5D80, 18,576 bytes); tp::rs::System owns it, and PassPostProcess, PassDOF, PassSSAOComposite and PassGlitchNoise use it.
 *
 * The chain (0x1408960D0, read): DepthUpsample, Velocity, Taa, DiffusionFilter, HeatShimmer, Luma, Brightness, Bloom, KawaseBloom,
 * LightStreak, LensBlur, LightShaft, LensGhost, ColorFilter, MotionBlur, FeedbackBlur, Fxaa, DisplayMap. Outside of it stand Upscale, Ssao,
 * Dof, Calibration, Glitch and two CopyPasses.
 *
 * Built are those that run with the settings as they come: DepthUpsample, Velocity, Taa, Luma, Brightness, KawaseBloom, Fxaa, DisplayMap and the copy.
 * The others wait for a setting of a stage or a script that PfxSettings does not have yet.
 */
class PfxSystem
{
public:
    static constexpr uint32_t kFramesInFlight = 2;
    static constexpr const char* kShaderPackName = "system/graphic/libtp/pfx_shader";

    /** @brief The chain's own pictures at its start. What is not there has a null view. */
    struct Inputs
    {
        PictureTarget m_Color; // linear, exposed
        PictureTarget m_Depth;
        PictureTarget m_Velocity; // in retail always missing here: VelocityPass makes it from the depth
        PictureTarget m_LinearDepth;
        PictureTarget m_MeasuredColor;                     // half the size, for LumaPass: settings +1360. Without it nothing is measured
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution; // CbDynamicResolution: settings +1400
        float m_ResolutionScale = 1.0f;                    // settings +1408: the part of the width that m_Color and m_Depth fill
    };

    /** @brief 0x1408960D0 (read). The PACKs, kShaderPackName and resident_shader, have to outlive the object. */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& ResidentShaders);
    void Finalize(void);

    /** @brief What the next Render goes by. Slot 5, 0x1408960A0 (read); retail keeps two frames of them. */
    PfxSettings& GetSettings(void) noexcept { return m_Settings; }
    const PfxSettings& GetSettings(void) const noexcept { return m_Settings; }

    /** @brief LumaPass::GetLuminance. Slot 23, 0x140896080 (read). */
    std::optional<float> GetMeasuredLuminance(void) const noexcept { return m_pLuma != nullptr ? m_pLuma->GetLuminance() : std::nullopt; }

    /** @brief Every pass that is on, in order. No pass may be open, and none is afterwards. Slot 7, 0x1408953C0 (read). */
    void Render(rhi::CommandList& Commands, const Inputs& Sources, const PictureTarget& Output, uint32_t FrameSlot);

    // For the passes, during Initialize and Render.
    rhi::Device& GetDevice(void) const noexcept { return *m_pDevice; }
    const rs::ScreenTriangle& GetTriangle(void) const noexcept { return m_Triangle; }
    const PictureTarget& GetOutput(void) const noexcept { return *m_pOutput; }
    const Inputs& GetSources(void) const noexcept { return *m_pSources; }
    uint32_t GetFrameSlot(void) const noexcept { return m_FrameSlot; }

    /** @brief Those of the last Render: +0xBC8, which slot 2, 0x140895B40, fills (read). */
    const PfxSettings& GetPreviousSettings(void) const noexcept { return m_PreviousSettings; }

    /** @brief A target of a part of the picture's size, until nobody holds it any more. Null when there is no memory. 0x1408F1770 (read). */
    BorrowedTarget Borrow(rhi::Format Format, float Scale = 1.0f);

    /** @brief One full-screen draw over all of Target. */
    void Draw(rhi::CommandList& Commands, const PictureTarget& Target, const rs::ScreenProgram& Program,
              const rhi::DescriptorSet& Set) const;

    /** @brief A pixel shader of either PACK behind pfx_vv. 0x14090C090 (read). */
    bool CreateProgram(rs::ScreenProgram& Program, const char* PixelShaderName, rhi::BlendMode Blend = rhi::BlendMode::Opaque) const;

    /** @brief Slots 16 and 18, 0x140895FE0 and 0x140896000 (read): from CalibrationPass. */
    const DisplayRange& GetDisplayRange(void) const noexcept { return m_DisplayRange; }

private:
    /** @brief A target of the pool; it is free while the pool alone holds it. */
    struct PooledTarget
    {
        rhi::Format m_Format;
        std::shared_ptr<PictureTarget> m_Target;
    };

    void RenderChain(rhi::CommandList& Commands);

    rhi::Device* m_pDevice = nullptr;
    const res::ResourcePack* m_pShaders = nullptr;
    const res::ResourcePack* m_pResidentShaders = nullptr;
    rhi::RefPtr<rhi::Shader> m_VertexShader; // pfx_vv
    rs::ScreenTriangle m_Triangle;           // +0x1188, with four samplers of its own that are like GxCentral's
    PfxSettings m_Settings;
    PfxSettings m_PreviousSettings;
    DisplayRange m_DisplayRange;
    std::unique_ptr<IPfxPass> m_Copy; // +0x4418
    std::vector<std::unique_ptr<IPfxPass>> m_Chain;
    const LumaPass* m_pLuma = nullptr; // one of the chain
    std::vector<PooledTarget> m_Pool;
    uint32_t m_PoolWidth = 0; // of the picture that its targets are parts of
    uint32_t m_PoolHeight = 0;
    const Inputs* m_pSources = nullptr;       // during Render
    const PictureTarget* m_pOutput = nullptr; // +0x4850, during Render
    uint32_t m_FrameSlot = 0;
};

} // namespace tp::gx
