#pragma once

#include <cstdint>

#include "libtp/fwk/GameLoopTask.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/ReferenceObject.h"

/**
 * @brief What is seen while a map comes. Retail's object is at 0x14277D5C0 and has no type information; the name is ours. It lies over
 * everything else. So far it is only black: its pictures and its pages of the diary are not built.
 */
class LoadingScreen final : public tp::fwk::GameLoopTask
{
public:
    static LoadingScreen& GetInstance(void);

    /** @brief 0x1400CD290 and 0x1400CC840 (read): both are requests, which the next Update sees. */
    void Show(void) noexcept;
    void Hide(void) noexcept;

    /** @brief Whether anything of it is seen, or will be. 0x1400C44B0 (read). */
    bool IsVisible(void) const noexcept { return m_bIsVisible || m_bIsShowAsked; }

    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;
    bool OnFinalize(void) override;

    uint64_t GetDrawnFrames(void) const noexcept { return m_DrawnFrames; }

private:
    static constexpr size_t kFramesInFlight = 2;

    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    bool m_bIsVisible = false;
    bool m_bIsShowAsked = false; // +0x78
    bool m_bIsHideAsked = false; // +0x79
    uint64_t m_DrawnFrames = 0;
};
