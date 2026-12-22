#pragma once

#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of the pfx_dof_blur shaders, by their reflection. */
struct CbDof
{
    float m_FocalDistance = 0.0f;
    float m_FocalRange = 0.0f;
    float m_FrontRange = 0.0f;
    float m_BackRange = 0.0f;
    float m_NearClip = 0.0f;
    float m_FarClip = 0.0f;
    float m_LuminanceLimit = 0.0f;
    float m_Padding1C = 0.0f;
};

/** @brief The numbers of pfx_dof_blur_x_p and _y_p: a weight for each pair of samples, the inner ones first. */
struct CbDofGauss
{
    static constexpr uint32_t kPairCount = 4;

    float m_Weights[kPairCount] = {};
};

/** @brief The numbers of pfx_dof_disk_blur_p. */
struct CbDofDisk
{
    static constexpr uint32_t kSampleCount = 25;

    float m_Samples[kSampleCount][4] = {}; // a way in parts of the picture, a weight, and nothing
};

/**
 * @brief The depth of field: what lies before the focus and what lies behind it are taken apart, blurred at a quarter of the size, and
 * laid over the sharp picture. Class name from RTTI (vtable 0x140D09810). It is not in PfxSystem's chain: tp::rs::PassDOF runs it over the
 * scene's light, before the transparent things are drawn.
 */
class DofPass
{
public:
    struct Inputs
    {
        PictureTarget m_Color; // read and written
        rhi::RefPtr<rhi::TextureView> m_Depth;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution; // CbDynamicResolution
        D3D11_VIEWPORT m_Viewport = {};                    // the part of both that the scene fills
        float m_NearClip = 0.0f;
        float m_FarClip = 0.0f;
    };

    bool Initialize(PfxSystem& Owner); // 0x1408F7970 (read)

    /** @brief 0x1408F5300 (read). */
    static bool IsEnabled(const PfxSystem& Owner, const Inputs& Sources) noexcept;

    /** @brief 0x1408F5520 (read). */
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands, const Inputs& Sources, uint32_t FrameSlot);

    /** @brief The weights of both samples of a pair and of all pairs add up to 1. 0x1408F5350 (read). */
    static CbDofGauss MakeGauss(float Deviation) noexcept;

    /** @brief For a picture of this size. In 0x1408F5DF0 (read). */
    static CbDofDisk MakeDisk(uint32_t Width, uint32_t Height) noexcept;

private:
    /** @brief What one Execute works with; the pictures are lent by the owner. */
    struct Frame
    {
        BorrowedTarget m_Color;      // the scene, with its edge drawn out over what it does not fill
        BorrowedTarget m_Depth;      // the same
        BorrowedTarget m_Half[2];    // behind the focus, before it: the colour times how blurred it is, and that in the alpha
        BorrowedTarget m_Quarter[2]; // the same
        BorrowedTarget m_Spare;      // as large as those
        BorrowedTarget m_Result;
        rhi::RefPtr<rhi::ConstantBufferView> m_Constants;
        rhi::RefPtr<rhi::ConstantBufferView> m_BlurConstants;

        bool Borrow(PfxSystem& Owner); // 0x1408F77A0 (read)
    };

    void Split(const PfxSystem& Owner, rhi::CommandList& Commands, const Inputs& Sources, const Frame& Pictures) const;

    /** @brief One side. In 0x1408F6C40 for the Gauss curve and 0x1408F5DF0 for the disk (read). */
    void Blur(const PfxSystem& Owner, rhi::CommandList& Commands, const Frame& Pictures, uint32_t Side) const;
    void Composite(const PfxSystem& Owner, rhi::CommandList& Commands, const Inputs& Sources, const Frame& Pictures) const;

    rs::ScreenProgram m_StretchColor;           // +0x158
    rs::ScreenProgram m_StretchDepth;           // +0x170
    rs::ScreenProgram m_Split;                  // +0x80: draws both sides at once
    rs::ScreenProgram m_Reduce;                 // +0x98: the same
    rs::ScreenProgram m_GaussX;                 // +0xB0
    rs::ScreenProgram m_GaussY;                 // +0xC8
    rs::ScreenProgram m_Disk;                   // +0xE0
    rs::ScreenProgram m_CompositeBoth;          // +0xF8
    rs::ScreenProgram m_CompositeFront;         // +0x110
    rs::ScreenProgram m_CompositeBack;          // +0x128
    rs::ScreenProgram m_Enlarge;                // +0x140
    rs::ScreenProgram m_CopyBack;               // +0x188
    PassConstants<CbDof> m_Constants;           // +0x1A0
    PassConstants<CbDofGauss> m_GaussConstants; // +0x1C0
    PassConstants<CbDofDisk> m_DiskConstants;   // +0x1E0
};

} // namespace tp::gx
