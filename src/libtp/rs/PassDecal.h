#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "libtp/gx/MeshLightmap.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/SceneDecal.h"
#include "libtp/rs/ScreenPass.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief CbDecalMatrix of rs_decal_vv and rs_gi_decal_4_p; the names are the shader's. Rows of 3 x 4. */
struct CbDecalMatrix
{
    float m_World[3][4];
    float m_InvWorld[3][4];
    float m_WorldRotOnly[3][4];
};

static_assert(sizeof(CbDecalMatrix) == 144);

struct CbDecalColor
{
    float m_BaseColor[4];
    float m_EmissiveIntensity[3];
    float m_Padding1C[5];
};

static_assert(sizeof(CbDecalColor) == 48);

struct CbDecal
{
    int32_t m_bEnabledAlphaFadeByAngle;
    int32_t m_bEnabledAlphaFadeByBoxHeight;
    int32_t m_bEnabledAlphaTest;
    float m_AngleFadeOutStartCosTheta;
    float m_AngleFadeOutEndCosTheta;
    float m_AngleFadeOutReciprocalCosDifference;
    float m_BoxHeight;
    float m_HeightFadeOutStartBoxHeight;
    float m_HeightFadeOutEndBoxHeight;
    float m_HeightFadeOutReciprocalRange;
    float m_AlphaTestThreshold;
    float m_Thickness;
    float m_CylinderProjectionAngleRate;
    float m_Padding34[3];
};

static_assert(sizeof(CbDecal) == 64);

/** @brief Paints decals into the G-buffer, before it is lit. Class name from RTTI (vtable 0x140CFAD48). */
class PassDecal
{
public:
    static constexpr uint32_t kTargetCount = 4; // of the G-buffer

    struct Inputs
    {
        std::span<const gx::SceneDecal> m_Decals;
        const rhi::DrawLump* m_pTarget = nullptr; // these targets, and the depth
        rhi::RefPtr<rhi::ConstantBufferView> m_Scene;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::ConstantBufferView> m_LightProbe;
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
        const gx::IndirectLight* m_pIndirectLight = nullptr;
        RenderSize m_Size;
    };

    /**
     * @brief 0x1408ABFB0 (read). Retail has three more programs, for decals without normals and for those that only shine: none of the
     * twelve in the game's files is like that (measured).
     */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders);

    /** @brief 0x1408ACCB0 (read). Does nothing without a decal. */
    void Record(rhi::CommandList& Commands, rhi::Device& Device, const Inputs& Sources, uint32_t FrameSlot);

    // What the constants of a decal are; 0x1407DB2E0, 0x1407DBE50 and 0x1407DC000 (read).
    static CbDecalMatrix MakeMatrix(const gx::SceneDecal& Decal) noexcept;
    static CbDecalColor MakeColor(const gx::SceneDecal& Decal) noexcept;
    static CbDecal MakeShape(const gx::SceneDecal& Decal) noexcept;

private:
    /** @brief In retail each node has its own. */
    struct Constants
    {
        gx::PassConstants<CbDecalMatrix> m_Matrix;
        gx::PassConstants<CbDecalColor> m_Color;
        gx::PassConstants<CbDecal> m_Shape;
    };

    bool CreateBox(rhi::Device& Device);

    ScreenProgram m_Program;        // +0x5F0
    ScreenProgram m_ShiningProgram; // +0x600, for those with a light of their own
    rhi::RefPtr<rhi::VertexBufferView> m_Vertices;
    rhi::RefPtr<rhi::IndexBufferView> m_Indices;
    std::vector<std::unique_ptr<Constants>> m_Constants;
};

} // namespace tp::rs
