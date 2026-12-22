#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "libtp/math/KMath.h"
#include "libtp/rs/ComputePass.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief A lamp of a group: tp::gx::ScenePointLightGroup's 48 bytes or SceneSpotLightGroup's 68 (RTTI; read in 0x1408B84B0). */
struct GroupLight
{
    K_MATH::CVector m_Position;
    K_MATH::CVector m_Direction; // of a spot light, away from the lamp
    float m_Color[3] = {};       // as a picture stores it
    float m_Range = 0.0f;
    float m_Intensity = 0.0f;
    float m_InnerAngle = 0.0f; // radians, across the cone
    float m_OuterAngle = 0.0f;
    float m_Falloff = 0.0f; // +0x24, only for one that is not physical; retail's effects have 4
    bool m_bIsSpot = false;

    /** @brief +0x28. Weaker with the square of the distance, and it ends where it is too dark to be seen. The others end at their range. */
    bool m_bIsPhysical = true;

    /** @brief +0x2C. Its intensity is not that of a lamp in the world: it looks the same at every exposure, as a flame does. */
    bool m_bIgnoresExposure = false;
};

/** @brief A lamp as the shader reads it; the names and the layout are the shader's own, by its reflection. */
struct PointSpotLight
{
    float m_WorldPosition[3];
    float m_bIsSpot;
    float m_Center[3]; // of the sphere in which it can be seen
    float m_Radius;
    float m_Color[3];
    float m_Falloff; // 0: with the square of the distance
    float m_Range;
    float m_InverseRange;
    float m_InverseSquaredRange;
    float m_Unknown3C; // retail writes 1; the shader does not read it
    float m_SpotDirection[3];
    float m_CosineOuter;
    float m_InverseCosineRange;
    uint32_t m_bEnableSpecular; // "enable_spacular"
};

static_assert(sizeof(PointSpotLight) == 88);

/**
 * @brief All lamps of a scene at once: a compute shader finds for every 16 x 16 pixels the lamps that reach them, and lights them from the
 * G-buffer. Class name from RTTI (vtable 0x140CFE8C0).
 */
class PassGroupLighting
{
public:
    static constexpr uint32_t kFramesInFlight = 2;
    static constexpr uint32_t kMaxLights = 512; // as many as the shader keeps for a tile; what lies behind is left out

    /** @brief What it reads, all by the shader's names. */
    struct Inputs
    {
        rhi::RefPtr<rhi::ConstantBufferView> m_Scene;
        std::array<rhi::RefPtr<rhi::TextureView>, 5> m_GBuffer; // 2 is the light that is there already
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
        rhi::RefPtr<rhi::TextureView> m_SkinTable; // preintegrated_skin_lut
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        RenderSize m_Size;
    };

    /** @brief 0x1408B8270. */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders);
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /**
     * @brief A lamp in the shader's form. The exposure only says how far it reaches; the light itself is exposed by the shader. In
     * 0x1408B84B0 with 0x140893420 (read).
     */
    static PointSpotLight MakeLight(const GroupLight& Source, float Ev) noexcept;

    /** @brief 0x1408B84B0 (read in parts: the lamps; retail also leaves out those that are too far away or outside of the picture). */
    void Record(rhi::CommandList& Commands, rhi::Device& Device, const Inputs& Sources, std::span<const GroupLight> Lights, float Ev,
                uint32_t FrameSlot);

    /** @brief The light of all lamps, on top of what was there. */
    const rhi::RefPtr<rhi::TextureView>& GetResult(void) const noexcept { return m_Target.m_View; }

    /** @brief The same picture as a target, for the passes that add to it. */
    const rhi::RefPtr<rhi::RenderTargetView>& GetTarget(void) const noexcept { return m_Target.m_Target; }

private:
    ComputeProgram m_Program;
    ComputeTarget m_Target;
    std::array<rhi::RefPtr<rhi::Buffer>, kFramesInFlight> m_Lights;
    std::array<rhi::RefPtr<rhi::BufferView>, kFramesInFlight> m_LightViews;
    rhi::RefPtr<rhi::Buffer> m_LightInfo; // CbLightInfo
};

} // namespace tp::rs
