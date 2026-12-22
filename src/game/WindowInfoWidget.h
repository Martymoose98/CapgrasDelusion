#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "game/InfoWindow.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"
#include "libtp/tanda/ResFontSdf.h"

/**
 * @brief The pictures of the information window. RTTI has a class for every size, WindowInfo2lineWidget to WindowInfo7lineWidget, over
 * WindowInfoWidgetBase (vtable 0x140BCA668); they differ in their composition only, so one stands for them here. The names of the
 * compositions and layers are those of the game's widget files.
 */
class WindowInfoWidget final : public InfoWindowView
{
public:
    static constexpr const char* kPackName = "ui/tanda/window/info";
    static constexpr const char* kSelectPackName = "ui/tanda/window/select";
    static constexpr const char* kMarkPackName = "ui/tanda/common/decision_mark";

    /** @brief Where its pictures and letters come from. All of it must outlive the widget. */
    struct Files
    {
        const tp::res::ResourcePack* m_pWindow = nullptr;
        const tp::res::ResourcePack* m_pSelect = nullptr;
        const tp::res::ResourcePack* m_pMark = nullptr;
        const tp::res::ResourcePack* m_pFontTextures = nullptr;
        const tp::tanda::ResFontSdf* m_pFont = nullptr;
    };

    explicit WindowInfoWidget(std::function<void(InfoWindowSound)> SoundPlayer) : m_SoundPlayer(std::move(SoundPlayer)) {}

    void SetFiles(const Files& Value) noexcept { m_Files = Value; }

    /** @brief Null while no window is to be seen. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Root.get(); }

    /** @brief 0x14045E120 with 0x14045E300 (read). */
    void OpenWindow(const InfoWindowText& Text) override;
    void ShowText(const InfoWindowText& Text) override;
    void SetMarked(int32_t Choice, bool IsMarked) override;
    void HideChoices(void) override;
    void ShowWaitIcon(void) override;
    void CloseWindow(void) override;
    void HideWindow(void) override;
    int32_t FindChoiceAt(float X, float Y) const override;
    void PlaySe(InfoWindowSound Sound) override { m_SoundPlayer(Sound); }

private:
    /** @brief WindowSelectMarkBtnWidget (vtable 0x140BCA6C0). */
    struct Button
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        tp::tanda::CompositionNode* m_pMark = nullptr;
    };

    void AddChoices(const InfoWindowText& Text);
    void SetText(tp::tanda::CompositionNode& Owner, const char* Layer, const std::string& Text) const;

    std::function<void(InfoWindowSound)> m_SoundPlayer;
    Files m_Files;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    tp::tanda::CompositionNode* m_pChoices = nullptr; // WindowSelectMarkBtnListWidget (vtable 0x140BCA768)
    std::vector<Button> m_Buttons;
};
