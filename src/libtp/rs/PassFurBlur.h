#pragma once

#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/rs/ScreenPass.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief The numbers of rs_fur_blur_p, by its reflection. */
struct CbFurBlur
{
    float m_FovScale = 1.0f;
    float m_MaxFurLength = 0.0f; // pixels from one look to the next, for the whole length
    float m_Unknown8 = 500.0f;   // the shader does not read it
    float m_PaddingC = 0.0f;
};

static_assert(sizeof(CbFurBlur) == 16);

/**
 * @brief Draws the light out along the hairs of a fur: its material writes the way they lie on the screen into the G-buffer, where others
 * have their normal. Class name from RTTI (vtable 0x140CFB370).
 *
 * That is what it is made for. As the shaders are, it changes nothing: the first one only lets a hair through where the alpha is 0, and the
 * second one takes the length from that alpha (read, and measured with our run of it).
 */
class PassFurBlur
{
public:
    struct Inputs
    {
        const SystemCbScene* m_pScene = nullptr;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::TextureView> m_Light;
        rhi::RefPtr<rhi::TextureView> m_BaseColor; // texGBuffer0: its alpha is the kind of the material
        rhi::RefPtr<rhi::TextureView> m_Normal;    // texGBuffer3
        RenderSize m_Size;
    };

    /** @brief The kind of material that it is for, as the G-buffer has it. */
    static constexpr uint32_t kFurMaterial = 2;

    /** @brief 0x1408ADC70 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& EffectShaders,
                    const res::ResourcePack& ResidentShaders);
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /**
     * @brief 0x1408AE1E0 (read). Retail only calls it in a frame with a fur in it (0x1408ADC30, read).
     * @param Light the target of the lit scene.
     */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, const rhi::DrawLump& Light, uint32_t FrameSlot);

    /** @brief A camera with a wide view sees short hairs, one with a narrow view no longer ones than at a quarter of a turn. */
    static CbFurBlur MakeConstants(const SystemCbScene& Scene) noexcept;

private:
    ScreenProgram m_Copy;
    ScreenProgram m_Extract;
    ScreenProgram m_Blur;
    ScreenTriangle m_Triangle;
    gx::PassConstants<CbFurBlur> m_Constants;
    gx::PictureTarget m_CopyTarget; // target 9 of the frame
    gx::PictureTarget m_Hairs;      // "ExtractFurVelocity"
};

} // namespace tp::rs
