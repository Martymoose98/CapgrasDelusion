#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "libtp/gx/KawaseBloomPass.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rs/ScreenPass.h"

/**
 * @brief The bloom of the title's scene: tp::gx::BrightnessPass and tp::gx::KawaseBloomPass in one object, with the game's own shaders.
 * Ours, for TitleSceneView, which draws the scene without tp::rs::System; it goes when that one does.
 *
 * DELIBERATE DIFFERENCE: retail's last step mixes the result with the picture into a new one (pfx_kawase_bloom_composite_p). Here that is
 * left to the caller, whose picture has several samples a pixel; GetBlurFactor and GetBaseFactor are the numbers for it.
 */
class TitleBloom
{
public:
    TitleBloom(void) = default;

    // The steps point at the targets.
    TitleBloom(const TitleBloom&) = delete;
    TitleBloom& operator=(const TitleBloom&) = delete;

    /** @param Shaders tp::gx::PfxSystem::kShaderPackName. */
    bool Initialize(tp::rhi::Device& Device, const tp::res::ResourcePack& Shaders);
    void Finalize(void);

    /**
     * @brief Everything that depends on the picture's size. Retail borrows its targets anew in every frame.
     * @param Picture the finished picture before the tone curve, one sample a pixel.
     */
    bool CreateTargets(const tp::gx::BloomSetting& Setting, const tp::rhi::RefPtr<tp::rhi::TextureView>& Picture, uint32_t Width,
                       uint32_t Height);

    /** @brief Records all steps. No pass may be open, and none is afterwards. The viewport is another one then. */
    void Record(tp::rhi::CommandList& Commands) const;

    /** @brief The blurred picture, a quarter of the size: to be read with four samples, half a pixel to each side. */
    const tp::rhi::RefPtr<tp::rhi::TextureView>& GetResult(void) const noexcept { return m_Targets[1].m_View; }

    uint32_t GetWidth(void) const noexcept { return m_Targets[1].m_Width; }
    uint32_t GetHeight(void) const noexcept { return m_Targets[1].m_Height; }

    float GetBlurFactor(void) const noexcept { return m_BlurFactor; }
    float GetBaseFactor(void) const noexcept { return m_BaseFactor; }

private:
    static constexpr uint32_t kLevelCount = tp::gx::KawaseBloomPass::kLevelCount;

    /** @brief A full-screen draw from one picture into another. */
    struct Step
    {
        const tp::gx::PictureTarget* m_pTarget = nullptr;
        const tp::rs::ScreenProgram* m_pProgram = nullptr;
        tp::rhi::RefPtr<tp::rhi::DescriptorSet> m_Set;
    };

    /** @brief The names are those of the shader's picture and constants. */
    bool AddStep(const tp::gx::PictureTarget& Into, const tp::rs::ScreenProgram& Program, const char* SourceName,
                 const tp::rhi::RefPtr<tp::rhi::TextureView>& Source, const char* ConstantsName, const void* Constants,
                 uint32_t ConstantSize);

    tp::rhi::Device* m_pDevice = nullptr;
    tp::rs::ScreenProgram m_Brightness;
    tp::rs::ScreenProgram m_Gauss;
    tp::rs::ScreenProgram m_Upscale;
    tp::rs::ScreenTriangle m_Triangle;
    tp::rhi::RefPtr<tp::rhi::Sampler> m_Sampler;

    tp::gx::PictureTarget m_Bright;
    std::array<tp::gx::PictureTarget, kLevelCount * 2>
        m_Targets; // for every size the one blurred across, then the one blurred down as well
    std::vector<Step> m_Steps;
    float m_BlurFactor = 0.0f;
    float m_BaseFactor = 1.0f;
};
