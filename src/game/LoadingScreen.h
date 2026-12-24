#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>

#include "game/TextDataMan.h"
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
 * Every second time it is the page of a diary, and once, when a script asks for it, that of a black book. Not built: the picture in which
 * the world of the new ending loads (loading_digital), and the companions in Yona's place.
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

    /** @brief For the title: nobody is seen but a sign, and the story begins with somebody again. +0xC49, set in 0x14070AE10 (read). */
    void ShowForTitle(void) noexcept;

    /** @brief The very first screen of a game is the diary if it is for one of two towns; later ones do not care. 0x1400CDC10 (read). */
    void SetFirstPage(bool IsDiary) noexcept { m_bBeginsWithDiary = IsDiary; }

    /** @brief The next screen is the black book. 0x1406F1B40 (read), a command of the scripts. */
    void RequestSeriousDiary(void) noexcept { m_bIsSeriousAsked = true; }

    /** @brief The next one is as if it were the very first, or not. +0x20, which each of them sets back. */
    void SetAsFirst(bool Value) noexcept { m_bHasStarted = !Value; }

    /** @brief So long the next one shows nothing but its colour. +0x80; that it can end meanwhile is inferred. */
    void SetFirstBlank(float Seconds) noexcept { m_NextBlank = Seconds; }

    /** @brief The colour behind the next one; nothing for that of the fade before it. +0x1C. */
    void SetWhite(const std::optional<bool>& Value) noexcept { m_IsWhite = Value; }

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
        Fills, // the bar goes to its end, and a diary waits for whoever reads
        Closes,
    };

    enum class Page : int32_t
    {
        Character,
        Diary,
        SeriousDiary,
    };

    /** @brief A book and its texts, which lie on its page. */
    struct Book
    {
        std::unique_ptr<tp::tanda::CompositionNode> m_Texts;
        tp::fwk::tanda::RenderProcessDefault::PageCamera m_Camera;
    };

    static constexpr size_t kBookCount = 2; // the diary and the black one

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

    bool CreateBooks(void);

    /** @brief A new picture. 0x1400C5480 (read). */
    void Choose(void);
    Page ChoosePage(void) noexcept;
    void ShowLayer(const char* Layer, bool IsShown) const;

    /** @brief One of the texts that the story allows by now, but not the last one again. 0x1400C4720 (read). */
    void ChooseText(void);

    /** @brief What the bar shows, 0 to 1. It says nothing about the files: retail's does not either. In 0x1400C5960 (read). */
    void UpdateBar(void);

    /** @brief The screen was asked to go: whether it can by now. 0x1400C3CE0 (read). */
    bool IsReadyToClose(float DeltaSeconds);
    void Close(void);

    /** @brief Nothing of it is seen any more. */
    void End(void);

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
    std::optional<bool> m_IsWhite;

    Page m_Page = Page::Character;   // +0x10
    bool m_bHasStarted = false;      // +0x20: there was one before
    bool m_bHasPageBefore = false;   // +0xC38
    bool m_bWasDiary = false;        // +0xC34
    bool m_bBeginsWithDiary = false; // +0x14
    bool m_bIsForTitle = false;      // +0xC49
    bool m_bIsSeriousAsked = false;  // +0xC4A
    float m_Progress = 0.0f;         // +0xC30
    float m_FullSeconds = 0.0f;      // +0xC40: a diary waits with a full bar
    int32_t m_LastText = 0;          // +0x8C

    TextLanguage m_Language = TextLanguage::English;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    tp::tanda::CompositionNode* m_pCharacter = nullptr;
    std::array<tp::tanda::CompositionNode*, static_cast<size_t>(Motion::Count)> m_Motions = {};
    std::array<Book, kBookCount> m_Books;
    CTextDataMan m_Texts;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    bool m_bIsPrepared = false;

    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    uint64_t m_DrawnFrames = 0;
    uint64_t m_FirstFrame = 0; // of those drawn, since it was shown
    float m_ShownSeconds = 0.0f;
    float m_NextBlank = 0.0f;    // +0x80
    float m_BlankSeconds = 0.0f; // +0x7C
};
