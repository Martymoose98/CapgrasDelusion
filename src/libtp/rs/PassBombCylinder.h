#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "libtp/gx/CylinderShape.h"
#include "libtp/gx/IcosahedronShape.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/rs/SceneBomb.h"
#include "libtp/rs/ScreenPass.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief CbTransform of the shaders rs_bomb; the one for a ball ends with the radius. */
struct CbBombTransform
{
    float m_Center[3] = {};
    float m_Radius = 0.0f;
    float m_Height = 0.0f;
    float m_Padding14[3] = {};
};

static_assert(sizeof(CbBombTransform) == 32);

/** @brief CbMaterial of the same: BombMaterial with colours that are light. */
struct CbBombMaterial
{
    BombMaterial m_Material;
    float m_Padding44[3] = {};
};

static_assert(sizeof(CbBombMaterial) == 80);

/** @brief Paints the scene where a bomb will reach. Class name from RTTI (vtable 0x140CFC120). */
class PassBombCylinder
{
public:
    struct Inputs
    {
        rhi::RefPtr<rhi::ConstantBufferView> m_Scene;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
        std::span<const SceneBomb> m_Cylinders;
        std::span<const SceneBomb> m_Spheres;
        RenderSize m_Size;
    };

    /** @brief 0x1408B0EC0 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders);

    /**
     * @brief Does nothing without a bomb. 0x1408B1310 (read).
     * @param Light the target of the lit scene with the scene's depth.
     */
    void Record(rhi::CommandList& Commands, rhi::Device& Device, const Inputs& Sources, const rhi::DrawLump& Light, uint32_t FrameSlot);

private:
    /** @brief In retail each node has its own. */
    struct Constants
    {
        gx::PassConstants<CbBombTransform> m_Transform;
        gx::PassConstants<CbBombMaterial> m_Material;
    };

    template <typename Shape>
    void Draw(rhi::CommandList& Commands, const Inputs& Sources, const ScreenProgram& Program, const Shape& Mesh,
              std::span<const SceneBomb> Bombs, size_t FirstConstants, uint32_t FrameSlot) const;

    ScreenProgram m_CylinderProgram; // +0x398; with its own vertex shader, not over the whole screen
    ScreenProgram m_SphereProgram;   // +0x3A8
    gx::CylinderShape m_Cylinder;    // +0x3B8
    gx::IcosahedronShape m_Sphere;   // GxCentral +0x228
    std::vector<std::unique_ptr<Constants>> m_Constants;
};

} // namespace tp::rs
