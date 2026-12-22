#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "game/TextLanguage.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/GameLoopTask.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/tanda/Node.h"

/**
 * @brief What is seen while a map comes: somebody who runs, or walks and stumbles, or waits, and letters that move. Retail's object is at
 * 0x14277D5C0 and has no type information; the name is ours. It lies over everything else, and is black (or white, as the fade before it
 * was) until its files are there.
 *
 * Not built: the page of a diary, which comes every second time in retail and in two towns (0x1400C4720), and the bar.
 */
class LoadingScreen final : public tp::fwk::GameLoopTask
{
public:
    static constexpr const char* kPackName = "ui/tanda/load/loading"; // in the widget's parameters

    static LoadingScreen& GetInstance(void);

    /** @brief Of the letters; to be set before the first frame. */
    void SetLanguage(TextLanguage Language) noexcept { m_Language = Language; }

    /** @brief 0x1400CD290 and 0x1400CC840 (read): both are requests, which the next Update sees. */
    void Show(void) noexcept;
    void Hide(void) noexcept;

    /** @brief Whether anything of it is seen, or will be. 0x1400C44B0 (read). */
    bool IsVisible(void) const noexcept { return m_Phase != Phase::Off || m_bIsShowAsked; }

    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;
    bool OnFinalize(void) override;

    uint64_t GetDrawnFrames(void) const noexcept { return m_DrawnFrames; }

private:
    static constexpr size_t kFramesInFlight = 2;

    enum class Phase : int32_t
    {
        Off,
        Shown,
        Closes,
    };

    /** @brief What the character does, by retail's numbers (0x140472230, read). */
    enum class Motion : int32_t
    {
        Stand = 0,
        Walk = 1,
        Run = 2,
        Stumble = 3,
        Count = 4,
    };

    /** @brief Which file is which. */
    enum Pack : size_t
    {
        Pack_Picture,
        Pack_System, // whose documents have the characters
        Pack_Shaders,
        Pack_Font,
        Pack_Texts,
        Pack_Count,
    };

    /** @brief Asks for the files, and makes the picture when they are there. */
    void Prepare(void);

    /** @brief The letters of all three ways to move. 0x140472BE0, 0x1404728A0 and 0x140472A40 (read). */
    void SetLetters(tp::tanda::CompositionNode& Root) const;

    /** @brief One of the ways to move, in the colour that can be seen. 0x140472D80 with 0x1404731E0 (read). */
    void ChooseLetters(bool IsWhite);

    /** @brief A new picture: who is seen, and whether they move. The part of 0x1400C5480 (read) for this page. */
    void Choose(void);

    /** @brief 0x140472230 (read). */
    void Play(Motion Wanted);
    bool IsAtEnd(Motion Playing) const noexcept;

    /** @brief 0x1400C5960 (read). */
    void Move(float DeltaSeconds);

    Phase m_Phase = Phase::Off;  // +0x00
    bool m_bIsShowAsked = false; // +0x78
    bool m_bIsHideAsked = false; // +0x79
    bool m_bStands = false;      // +0x04 is 2
    Motion m_Motion = Motion::Stand;
    float m_MotionSeconds = 0.0f; // +0x0C
    float m_ClearColour = 0.0f;

    TextLanguage m_Language = TextLanguage::English;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    tp::tanda::CompositionNode* m_pCharacter = nullptr;
    std::array<tp::tanda::CompositionNode*, static_cast<size_t>(Motion::Count)> m_Motions = {};
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    bool m_bIsPrepared = false;

    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    uint64_t m_DrawnFrames = 0;
    uint64_t m_FirstFrame = 0; // of those drawn, since it was shown
    float m_ShownSeconds = 0.0f;
};
