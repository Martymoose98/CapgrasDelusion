#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "game/StageEnvironment.h"
#include "game/TitleScene.h"
#include "libtp/gx/KawaseBloomPass.h"
#include "libtp/gx/MaterialInstance.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/rhi/Device.h"

/**
 * @brief Draws a TitleScene from the game's own meshes, materials and textures. Ours: it stands where retail's renderer, tp::rs, will.
 * The surfaces, the lights, the bloom and the exposure follow retail's code and the title's record of the game's settings, the frame does
 * not: one lit pass instead of a G-buffer, and a mirrored second view instead of reflections found in the picture.
 */
class TitleSceneView
{
public:
    TitleSceneView(void) = default;

    TitleSceneView(const TitleSceneView&) = delete;
    TitleSceneView& operator=(const TitleSceneView&) = delete;

    /** @brief Compiles the shaders. The scene is only read, and has to outlive the view. */
    bool Initialize(const TitleScene& Scene);

    /** @brief Lets go of everything; the render system has to be idle. */
    void Finalize(void);

    /** @brief The scene's PACKs or the view's own are still on their way. */
    bool IsLoading(void) const;

    /**
     * @brief Records the picture into every pixel of the back buffer. No pass may be open, and none is afterwards: a 2D layer goes on top
     * in a pass of its own. Nothing is recorded while the scene is not shown. The caller records GxCentral's copies before it.
     */
    void Record(tp::rhi::CommandList& Commands, float Seconds, uint32_t Width, uint32_t Height);

private:
    static constexpr uint32_t kFramesInFlight = 2; // one is recorded while the other is replayed
    static constexpr uint32_t kMaxLights = 16;     // the shader source has the same number

    enum class View : uint32_t
    {
        Mirror, // from below the water, for its reflections
        Main,
        Count,
    };

    enum class Kind : uint32_t
    {
        Standard,
        Water,
        Transparent,
        Count,
    };

    struct LightConstants
    {
        float m_Position[3];
        float m_InverseSquaredRange;
        float m_Color[3];
        float m_ConeScale;
        float m_Direction[3];
        float m_ConeOffset;
    };

    struct ViewConstants
    {
        tp::K_MATH::CMatrix m_ViewProjection;
        float m_Eye[3];
        float m_Seconds;
        float m_ClipPlane[4];
        float m_WaterHeight;
        uint32_t m_LightCount;
        float m_ReflectionIntensity;
        float m_Padding;
        LightConstants m_Lights[kMaxLights];
    };

    struct PictureConstants
    {
        float m_PixelSize[2];
        float m_BloomFactor;
        float m_SceneFactor;
    };

    struct MaterialConstants
    {
        tp::K_MATH::CMatrix m_World;
        float m_ColorScale[4];
        float m_UvLayers[3][4];
        float m_UvRotations[3];
        float m_Distortion;
        float m_EmissiveIntensity;
        float m_AlphaThreshold;
        float m_Padding[2];
    };

    using FrameDescriptors = std::array<tp::rhi::RefPtr<tp::rhi::DescriptorSet>, kFramesInFlight>;

    /** @brief One submesh with its material. */
    struct DrawItem
    {
        Kind m_Kind = Kind::Standard;
        bool m_bTwoSided = false;
        const tp::gx::ResMesh::ShapeBuffers* m_pShape = nullptr;
        uint32_t m_FirstIndex = 0;
        uint32_t m_IndexCount = 0;
        FrameDescriptors m_Descriptors;
        const EffectModel* m_pMover = nullptr; // for a part that moves
        tp::rhi::RefPtr<tp::rhi::Buffer> m_Constants;
    };

    /** @brief A picture with a depth that is drawn into and read later in the frame. */
    struct Target
    {
        tp::rhi::RefPtr<tp::rhi::TextureView> m_View;
        tp::rhi::RefPtr<tp::rhi::DrawLump> m_Lump;
    };

    using KindPipelines = std::array<tp::rhi::RefPtr<tp::rhi::PipelineState>, 2>; // by whether both sides are drawn
    using ViewPipelines = std::array<KindPipelines, static_cast<size_t>(Kind::Count)>;
    template <typename T>
    using PerView = std::array<T, static_cast<size_t>(View::Count)>;

    bool CreatePipelines(void);
    bool CreateMeshPipelines(void);
    bool CreateTargets(uint32_t Width, uint32_t Height);
    bool CreateTarget(Target& Result, uint32_t Width, uint32_t Height, uint32_t SampleCount, bool HasDepth);
    bool CreateDescriptors(void);
    bool CreatePictureDescriptors(void);
    bool ReadSettings(void);

    void CollectItems(void);
    void CollectEffects(void);
    void AddMesh(const MeshInstance& Instance, const tp::gx::ResMesh& Mesh);
    bool AddItem(const tp::res::ResourcePack& MeshPack, const tp::gx::ResMesh& Mesh, const tp::gx::tpGxMeshHead::SubMesh& Part,
                 const tp::K_MATH::CMatrix& World, const EffectModel* Mover);
    bool DescribeMaterial(const tp::K_MATH::CMatrix& World, const tp::res::ResourcePack& Pack,
                          const tp::gx::tpGxMaterialInstanceV2& Material, DrawItem& Item);

    void WriteViewConstants(uint32_t FrameSlot, float Seconds);
    void MoveItems(uint32_t FrameSlot);
    void DrawScene(tp::rhi::CommandList& Commands, View From, uint32_t FrameSlot);
    void DrawItems(tp::rhi::CommandList& Commands, View From, Kind Wanted, uint32_t FrameSlot);
    void DrawScreen(tp::rhi::CommandList& Commands, const wchar_t* Name, const tp::rhi::DrawLump& Lump,
                    const tp::rhi::PipelineState& Pipeline, const tp::rhi::DescriptorSet& Descriptors);

    const TitleScene* m_pScene = nullptr;
    StageEnvironmentFiles m_EnvironmentFiles;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_BloomShaders;
    const tp::gx::BloomSetting* m_pBloomSetting = nullptr; // in m_EnvironmentFiles
    float m_Exposure = 1.0f;
    float m_ReflectionIntensity = 0.0f;
    bool m_bCollected = false;
    bool m_bEffectsCollected = false;
    uint32_t m_Frame = 0;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;

    PerView<ViewPipelines> m_Pipelines;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_ResolvePipeline;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_PicturePipeline;
    tp::rhi::RefPtr<tp::rhi::Sampler> m_MaterialSampler;
    tp::rhi::RefPtr<tp::rhi::Sampler> m_ScreenSampler;
    PerView<tp::rhi::RefPtr<tp::rhi::Buffer>> m_ViewConstants;

    PerView<Target> m_Targets;
    Target m_Resolved; // the main view with one sample a pixel
    tp::gx::KawaseBloomPass m_Bloom;
    PerView<FrameDescriptors> m_ViewDescriptors;
    tp::rhi::RefPtr<tp::rhi::DescriptorSet> m_ResolveDescriptors;
    tp::rhi::RefPtr<tp::rhi::DescriptorSet> m_PictureDescriptors;
    std::vector<DrawItem> m_Items;
};
