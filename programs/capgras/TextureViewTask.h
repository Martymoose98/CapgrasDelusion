#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "libtp/fwk/GameLoopTask.h"
#include "libtp/fwk/Win32Application.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief Shows the textures of a PACK and of the packs it depends on: all of them side by side, or one at its own size. Ours: it
 * stands where retail's renderer, TaskAppRender, will.
 */
class TextureViewTask final : public tp::fwk::GameLoopTask, public tp::fwk::Win32::IWindowMessageHook
{
public:
    /**
     * @param PackName the PACK; empty for the engine's resident textures, which the boot loads.
     * @param FirstName the start of a texture's name to show alone; empty to begin with all of them.
     */
    TextureViewTask(std::string PackName, std::string FirstName, tp::fwk::Win32::Application& Owner);

    void SetResidentPack(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Pack) { m_ResidentPack = Pack; }
    bool HasFailed(void) const noexcept { return m_bFailed; }

    /** @brief How many frames have been recorded with the textures in them. */
    uint64_t GetDrawnFrames(void) const noexcept { return m_DrawnFrames; }

    /** @brief Arrows choose, Enter shows one or all, Escape closes the window. Called on the window's thread. */
    bool OnMessage(HWND hWindow, UINT Message, WPARAM wParam, LPARAM lParam) override;

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

private:
    static constexpr size_t kFramesInFlight = 2; // one is recorded while the other is replayed

    /** @brief What the pixel shaders read: 16 bytes at b0. */
    struct Constants
    {
        float m_Slice = 0.0f; // of a 3D texture, 0 to 1
        uint32_t m_Flags = 0;
        float m_Padding[2] = {};
    };

    struct ShownTexture
    {
        const tp::gx::ResTexture* m_pTexture = nullptr;
        tp::rhi::RefPtr<tp::rhi::Buffer> m_Constants;
        tp::rhi::RefPtr<tp::rhi::DescriptorSet> m_Descriptors[kFramesInFlight];
        uint32_t m_Flags = 0;
    };

    struct Rectangle
    {
        float m_Left;
        float m_Top;
        float m_Width;
        float m_Height;
    };

    bool CreatePipelines(void);
    void CollectTextures(const tp::res::ResourcePack& Pack);
    bool AddTexture(const tp::gx::ResTexture& Texture);
    bool FailWith(const char* Reason);
    void ChooseGrid(void);
    void ReportSelection(void);
    Rectangle GetCell(size_t Index) const;
    Rectangle FitInto(const Rectangle& Area, const ShownTexture& Shown, bool Enlarge) const;
    void DrawTexture(tp::rhi::CommandList& List, size_t Index, const Rectangle& Area, size_t FrameSlot);
    static void SetViewport(tp::rhi::CommandList& List, const Rectangle& Area);

    std::string m_PackName;
    std::string m_FirstName;
    tp::fwk::Win32::Application& m_Owner;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_ResidentPack;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
    bool m_bFailed = false;
    uint64_t m_DrawnFrames = 0;

    std::vector<std::unique_ptr<ShownTexture>> m_Textures;
    std::atomic<int32_t> m_StepsRight = 0; // key presses not acted on yet
    std::atomic<int32_t> m_StepsDown = 0;
    std::atomic<int32_t> m_Toggles = 0;
    size_t m_Selected = 0;
    size_t m_Columns = 1;
    bool m_bShowsAll = true;
    float m_Seconds = 0.0f;

    tp::rhi::RefPtr<tp::rhi::Sampler> m_Sampler;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_BackgroundPipeline;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_FramePipeline;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_FlatPipeline;   // 2D
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_VolumePipeline; // 3D
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_CubePipeline;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
};
