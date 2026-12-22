#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "game/CaptionTexts.h"
#include "game/EventCaptionBoardWidget.h"
#include "game/UiFont.h"

/** @brief What captions need from the outside. Ours: retail's calls its widgets directly. */
class CaptionView
{
public:
    virtual ~CaptionView(void) = default;

    /** @brief The picture over which it is written comes, and with it the text. */
    virtual void OpenCaption(CaptionSentence::Place Place, const std::string& Text) = 0;
    virtual void CloseCaption(bool IsAtOnce) = 0;

    /** @brief The time in which it goes is over too. What has no picture of going stays until then. */
    virtual void EndCaption(void) {}
};

/**
 * @brief The clock of the captions: which sentence is there and when it goes. Class name from RTTI (vtable 0x140ACB580); the object is at
 * 0x1427262F0 and has two more for the scenes, which are not built.
 */
class CCaptionText
{
public:
    CCaptionText(CaptionView& View, const CaptionTexts& Texts) noexcept : m_View(View), m_Texts(Texts) {}

    /** @brief 0x1400BA810 (read). @return false when there is no such caption */
    bool Start(int32_t Number);
    bool Start(const CaptionRecord* pRecord);

    /** @brief One frame. 0x1400BA4B0 (read). */
    void Update(float DeltaSeconds);

    /** @brief Goes on as if so much time had passed since its beginning, and what was said before had been read. Ours. */
    void SkipTo(float Seconds);

    /** @brief Ends it. */
    void Close(bool IsAtOnce);

    /** @brief Until the last sentence has gone. 0x1400BA7D0 (read). */
    bool IsPlaying(void) const noexcept { return m_pRecord != nullptr; }

    /** @brief The times of a sentence go with the voices, 0 for the Japanese and 1 for the English. 0x1400BA050 (read). */
    void SetVoices(size_t Which) noexcept { m_Voices = Which; }

private:
    void StartSentence(size_t Index);

    CaptionView& m_View;
    const CaptionTexts& m_Texts;
    const CaptionRecord* m_pRecord = nullptr; // +0x1AE28
    size_t m_Sentence = 0;                    // +0x1AE30
    float m_Seconds = 0.0f;                   // +0x1AE34, since the caption began
    bool m_bIsOpen = false;
    bool m_bIsClosing = false;
    size_t m_Voices = 0;
};

/**
 * @brief A caption over a black or a white picture. RTTI has a class for each composition, EventCaptionBoardCenterSingleWidget and so on;
 * one stands for them here.
 */
class CaptionWidget
{
public:
    static constexpr const char* kPackName = "ui/tanda/event/event_caption";

    void SetFiles(const tp::res::ResourcePack& Pack, const UiFont& Font) noexcept;
    void Open(CaptionSentence::Place Place, const std::string& Text);
    void Close(bool IsAtOnce);
    void Update(float DeltaSeconds);

    /** @brief Null while nothing of it is to be seen. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Root.get(); }

private:
    const tp::res::ResourcePack* m_pPack = nullptr;
    UiFont m_Font;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
};

/** @brief The captions that the scripts ask for: texts, clock and pictures together. Ours; retail has it all in CCaptionText. */
class ScriptCaptions final : private CaptionView
{
public:
    static ScriptCaptions& GetInstance(void);

    /** @brief The PACKs must stay until Finalize. */
    void SetFiles(const tp::res::ResourcePack& Picture, const tp::res::ResourcePack& Board, const tp::res::ResourcePack& Texts,
                  const UiFont& Font);
    void Finalize(void);

    /** @brief Whether it is written on the board, which nobody opens but a script. */
    bool NeedsBoard(int32_t Number) const;

    /** @brief _SetCaption (0x1406F85A0) and _StartCaption (0x140707660). */
    void Start(int32_t Number);
    bool IsPlaying(void) const noexcept { return m_Clock.IsPlaying(); }
    void Close(bool IsAtOnce) { m_Clock.Close(IsAtOnce); }

    // Those of a scene of the story have a clock of their own, which goes with the scene. +0x1CF10 of retail's object.

    /** @brief Those out of the file with the scene's name, if there is one: 129 scenes have some. 0x1400B9920 and 0x1400B9850 (read). */
    void StartScene(const std::string& Name);

    /** @brief 0x1400B9790 (read). */
    void UpdateScene(float Seconds) { m_SceneClock.Update(Seconds); }

    /** @brief To a moment of the scene that has not come one frame after the other. Ours. */
    void SkipSceneTo(float Seconds) { m_SceneClock.SkipTo(Seconds); }

    /** @brief Whatever is said, of a scene or not, is over. 0x1400B9B20 (read). */
    void CloseAll(void);

    /** @brief Only what is over the whole picture goes; its time goes on. 0x140451820 (read). */
    void ClosePicture(void) { m_Widget.Close(false); }
    void Update(float DeltaSeconds);

    /** @brief The picture, or null. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Widget.GetRoot(); }

    /** @brief The belts above and below, which scripts open for themselves; +0x518 of the object at 0x14277E230. */
    EventCaptionBoardWidget& GetBoard(void) noexcept { return m_Board; }

private:
    ScriptCaptions(void) : m_Clock(*this, m_Texts), m_SceneClock(*this, m_SceneTexts) {}

    void OpenCaption(CaptionSentence::Place Place, const std::string& Text) override;
    void CloseCaption(bool IsAtOnce) override;
    void EndCaption(void) override { m_Board.SetText(""); }

    CaptionTexts m_Texts;
    CaptionWidget m_Widget;
    EventCaptionBoardWidget m_Board;
    CCaptionText m_Clock;
    const tp::res::ResourcePack* m_pTextPack = nullptr;
    TextLanguage m_Language = TextLanguage::English;
    CaptionTexts m_SceneTexts;
    CCaptionText m_SceneClock;
};
