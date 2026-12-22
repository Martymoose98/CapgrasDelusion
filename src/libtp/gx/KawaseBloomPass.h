#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief Which pass answers to a BloomSetting. 0x1408F8180 and 0x1408FEB20 (read). */
enum class BloomKind : uint8_t
{
    Bloom = 1,  // tp::gx::BloomPass
    Kawase = 3, // tp::gx::KawaseBloomPass
};

/**
 * @brief A record of bloom_setting.bxon, in the order in which the renderer's settings hold it from +108 on (read). The fields are named
 * after the shaders' constants that they end up in.
 */
struct BloomSetting
{
    float m_Intensity;
    float m_Unknown; // the Kawase bloom does not read it
    float m_Threshold;
    float m_UpperLimit;
    float m_Deviation;   // of the Gauss curve, in pixels of the smallest step
    float m_BlurRate;    // how much of the blurred picture is added
    float m_BaseRate;    // how much of the picture itself stays
    float m_LevelWeight; // how much more each smaller picture counts than the one before
    BloomKind m_Kind;
    uint8_t m_Quality;
    uint8_t m_Padding[2];
};

static_assert(sizeof(BloomSetting) == 36);

/**
 * @brief The light round what is bright, with the game's own shaders: the bright parts of the picture, blurred at four sizes, the smaller
 * ones added to the larger. Class name from RTTI (vtable 0x140D0AB28); Execute is 0x1408FEF50 (read). The bright parts come from the pass
 * in front of it in retail, BrightnessPass (vtable 0x140D0AF70, Execute 0x140901250, read); here one object does both.
 *
 * DELIBERATE DIFFERENCE: retail's last step mixes the result with the picture into a new one (pfx_kawase_bloom_composite_p). Ours leaves it
 * to the caller, whose picture has several samples a pixel; GetBlurFactor and GetBaseFactor are the numbers for it.
 */
class KawaseBloomPass
{
public:
    static constexpr const char* kShaderPackName = "system/graphic/libtp/pfx_shader";

    KawaseBloomPass(void) = default;

    // The steps point at the targets.
    KawaseBloomPass(const KawaseBloomPass&) = delete;
    KawaseBloomPass& operator=(const KawaseBloomPass&) = delete;

    /** @brief 0x1408FEBD0 and 0x140901150 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders);

    void Finalize(void);

    /**
     * @brief Everything that depends on the picture's size. Retail borrows its targets anew in every frame.
     * @param Picture the finished picture before the tone curve, one sample a pixel.
     */
    bool CreateTargets(const BloomSetting& Setting, const rhi::RefPtr<rhi::TextureView>& Picture, uint32_t Width, uint32_t Height);

    /** @brief Records all steps. No pass may be open, and none is afterwards. The viewport is another one then. */
    void Record(rhi::CommandList& Commands) const;

    /** @brief The blurred picture, a quarter of the size: to be read with four samples, half a pixel to each side. */
    const rhi::RefPtr<rhi::TextureView>& GetResult(void) const noexcept { return m_Targets[1].m_View; }

    uint32_t GetWidth(void) const noexcept { return m_Targets[1].m_Width; }
    uint32_t GetHeight(void) const noexcept { return m_Targets[1].m_Height; }

    float GetBlurFactor(void) const noexcept { return m_BlurFactor; }
    float GetBaseFactor(void) const noexcept { return m_BaseFactor; }

private:
    static constexpr uint32_t kLevelCount = 4;

    struct Target
    {
        rhi::RefPtr<rhi::TextureView> m_View;
        rhi::RefPtr<rhi::DrawLump> m_Lump;
        uint32_t m_Width = 0;
        uint32_t m_Height = 0;
    };

    /** @brief A full-screen draw from one picture into another. */
    struct Step
    {
        const Target* m_pTarget = nullptr;
        const rhi::PipelineState* m_pPipeline = nullptr;
        rhi::RefPtr<rhi::DescriptorSet> m_Descriptors;
    };

    bool CreateTarget(Target& Result, uint32_t Width, uint32_t Height);
    bool AddStep(const Target& Into, const rhi::PipelineState& Pipeline, const rhi::RefPtr<rhi::TextureView>& Source, const void* Constants,
                 uint32_t ConstantSize);

    rhi::Device* m_pDevice = nullptr;
    rhi::RefPtr<rhi::PipelineState> m_BrightnessPipeline;
    rhi::RefPtr<rhi::PipelineState> m_GaussPipeline;
    rhi::RefPtr<rhi::PipelineState> m_UpscalePipeline;
    rhi::RefPtr<rhi::Sampler> m_Sampler;
    rhi::RefPtr<rhi::VertexBufferView> m_Triangle;

    Target m_Bright;
    std::array<Target, kLevelCount * 2> m_Targets; // for every size the one blurred across, then the one blurred down as well
    std::vector<Step> m_Steps;
    float m_BlurFactor = 0.0f;
    float m_BaseFactor = 1.0f;
};

} // namespace tp::gx
