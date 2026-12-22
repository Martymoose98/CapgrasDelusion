#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "libtp/gx/PassBindings.h"
#include "libtp/gx/PfxSystem.h"
#include "libtp/gx/SceneMesh.h"
#include "libtp/rs/MaterialPassInitializers.h"

namespace tp::rs
{

/**
 * @brief The meshes that are drawn behind the lighting, by what their materials do. Those that write a depth are drawn earlier, in front of
 * the volume fog and the depth of field, and a mesh is only in one of the two lists of its kind. In SceneTraverse 0x1407E8710 with
 * 0x1407E1F60 and 0x1408BF260 (read), as lists at the pointer that System's slot 23 gives.
 */
struct MaterialEffectMeshes
{
    using List = std::vector<const gx::SceneMesh*>;

    List m_Transparent;         // +0x138, then those at many places, +0x168
    List m_TransparentDepthOut; // +0x288, +0x2A0
    List m_Distorting;          // +0x228, +0x240
    List m_DistortingDepthOut;  // +0x258, +0x270

    /**
     * @brief Sorts them out. The farthest along the camera's view first, by the place of the whole mesh; those at many places behind them
     * as they come, and so are the distorting ones that write a depth.
     */
    static MaterialEffectMeshes Make(std::span<const gx::SceneMesh* const> Meshes, const K_MATH::CMatrix& View);
};

/** @brief What the passes behind the lighting have in common. */
struct MaterialEffectInputs
{
    gx::MeshPassContext m_Context;                 // the pass and the bindings are set by the pass
    const gx::PassBindings* m_pBindings = nullptr; // light, shadows and fog
    const rhi::DrawLump* m_pTarget = nullptr;      // the lit picture and the depth
    D3D11_VIEWPORT m_Viewport = {};
    D3D11_RECT m_Scissor = {};
};

/**
 * @brief What is seen through: "tr_pass" of the materials, blended onto the lit picture. Class name from RTTI (vtable 0x140CF83C0). Not
 * built: the bullets, which it draws behind them (CbBarrage).
 */
class PassTransparent
{
public:
    /** @brief 0x1408A5C90 (read). PassDepthOutTransparent 0x1408C6280 (read) does the same with the other list. */
    static void Record(rhi::CommandList& Commands, const MaterialEffectInputs& Sources, std::span<const gx::SceneMesh* const> Meshes);
};

/**
 * @brief What bends the picture behind it: glass, water, hot air. Class name from RTTI (vtable 0x140D02890). The materials of
 * "distortion_pass" read a copy of the lit picture, and write into the picture itself.
 */
class PassDistortion
{
public:
    /** @brief 0x1408C32C0 (read). */
    bool Initialize(gx::PfxSystem& Effects);
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /**
     * @brief Does nothing without a mesh. 0x1408C3AC0 (read), which copies the picture in any case. PassDepthOutDistortion 0x1408C5710
     * (read) does the same with the other list.
     */
    void Record(rhi::CommandList& Commands, gx::PfxSystem& Effects, const MaterialEffectInputs& Sources,
                std::span<const gx::SceneMesh* const> Meshes, const rhi::RefPtr<rhi::TextureView>& Light);

    /** @brief Copies the lit picture as it is now. @return the copy, which the next one replaces. */
    const rhi::RefPtr<rhi::TextureView>& CopyLight(rhi::CommandList& Commands, gx::PfxSystem& Effects,
                                                   const rhi::RefPtr<rhi::TextureView>& Light);

private:
    ScreenProgram m_Copy;
    gx::PictureTarget m_CopyTarget; // target 9 of the frame
};

/** @brief What such a material adds on top: "distortion_tr_pass". Class name from RTTI (vtable 0x140D02F50). */
class PassDistortionTransparent
{
public:
    /** @brief 0x1408C4680 (read). */
    static void Record(rhi::CommandList& Commands, const MaterialEffectInputs& Sources, std::span<const gx::SceneMesh* const> Meshes);
};

} // namespace tp::rs
