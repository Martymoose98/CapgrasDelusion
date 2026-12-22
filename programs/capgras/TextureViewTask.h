#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "common/Game.h"
#include "libtp/fwk/GameLoopTask.h"
#include "libtp/fwk/Win32Application.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief Shows the textures of one PACK, one at a time, in the middle of the window: at their own size, or smaller if they do not
 * fit. Ours: retail has no such task. It draws where retail's TaskAppRender will.
 */
class TextureViewTask final : public tp::fwk::GameLoopTask, public tp::fwk::Win32::IWindowMessageHook
{
public:
    /**
     * @param Folder the game's folder.
     * @param PackName the PACK in it.
     * @param FirstName the start of the first texture's name; empty for the PACK's first one.
     */
    TextureViewTask(std::string Folder, std::string PackName, std::string FirstName, tp::fwk::Win32::Application& Owner);

    bool HasFailed(void) const noexcept { return m_bFailed; }

    /** @brief Left and right change the texture, Escape closes the window. Called on the window's thread. */
    bool OnMessage(HWND hWindow, UINT Message, WPARAM wParam, LPARAM lParam) override;

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

private:
    struct ShownTexture
    {
        std::string m_Name;
        tp::gx::ResTexture m_Texture;
        tp::rhi::RefPtr<tp::rhi::DescriptorSet> m_Descriptors;
        bool m_bSrgb = false;
    };

    bool LoadPack(void);
    bool CreatePipelines(void);
    bool AddTexture(const tp::res::PackHeader::File& File);
    D3D11_VIEWPORT GetViewport(const ShownTexture& Shown) const;

    std::string m_Folder;
    std::string m_PackName;
    std::string m_FirstName;
    tp::fwk::Win32::Application& m_Owner;
    bool m_bFailed = false;

    std::unique_ptr<tp::res::ResourcePack> m_Pack;
    std::vector<std::unique_ptr<ShownTexture>> m_Textures;
    std::atomic<int32_t> m_Steps = 0; // key presses not acted on yet
    size_t m_Current = 0;

    tp::rhi::RefPtr<tp::rhi::Sampler> m_Sampler;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_BackgroundPipeline;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_LinearPipeline;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_SrgbPipeline;

    // One list is recorded while the other is replayed.
    static constexpr size_t kListCount = 2;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kListCount];
};
