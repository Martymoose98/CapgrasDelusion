#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "game/BookParts.h"
#include "game/ButtonHelp.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/UiFont.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/tanda/Node.h"

/**
 * @brief What the smaller menus have in common: they load their files, put pictures out of them on the screen one above the other, and go
 * when the last of these has reached its end. Ours: in retail the base class of all menus does it (0x140083E20 and its neighbours).
 */
class TandaScreen : public MenuScreen
{
public:
    explicit TandaScreen(const InputManager& Input) noexcept : m_Input(Input) {}

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }

    bool IsReady(void) const noexcept final { return m_bHasFailed || m_bIsThere; }
    bool IsDone(void) const noexcept final { return m_bHasFailed || (m_bCloses && HasGone()); }
    bool IsClosed(void) const noexcept final { return m_Packs.empty(); }

    /** @brief Whether a key would count now. */
    bool IsListening(void) const noexcept { return m_bIsThere && !m_bHasFailed && !m_bCloses && IsWaiting(); }

    bool OnInitialize(State Next) final;
    bool OnFinalize(void) final;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) final;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) final;

protected:
    static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };

    /** @brief The files that it needs besides the font, the shaders and the bar with the buttons. */
    virtual std::vector<const char*> GetPackNames(void) const = 0;

    /** @brief The hash of one more file's name: the picture of a place, whose names only the program's table has as hashes. 0 for none. */
    virtual uint32_t GetPlaceHash(void) const { return 0; }

    /** @brief A window that asks something; it lies over everything. Null while there is none. */
    virtual tp::tanda::CompositionNode* GetWindow(void) const { return nullptr; }

    /** @brief Whether the game stands still from the first moment until the menu closes. */
    virtual bool HoldsGame(void) const { return true; }

    /** @brief All files are there. False when something is missing in them: then the menu ends at once. */
    virtual bool CreatePicture(void) = 0;

    /** @brief A frame, before the pictures move on. Also while it closes. */
    virtual void UpdateMenu(const MenuInput& Input, float DeltaSeconds) = 0;

    /** @brief The pictures go now, and with them all that points into them. */
    virtual void Release(void) {}

    /** @brief Whether the pictures stand still, so that the player can choose. */
    virtual bool IsWaiting(void) const noexcept { return true; }

    /** @brief Whether nothing is seen any more after Close: every picture that has a marker for it is there. */
    virtual bool HasGone(void) const noexcept;

    /** @brief One more picture above the others, which begins to open; null and a line in the log when it is not there. */
    tp::tanda::CompositionNode* AddRoot(const char* PackName, const char* FileName, const char* Composition);

    /** @brief One of GetPackNames; null when it is not there. */
    const tp::res::ResourcePack* FindPack(const char* PackName) const noexcept;

    /** @brief All pictures go. Once only. */
    void Close(void);
    bool IsClosing(void) const noexcept { return m_bCloses; }
    void SetGameHeld(bool IsHeld);

    /** @brief The text that all maps share, or a map's own, with the player's name in it. */
    std::string GetText(int32_t Number) const { return m_Tools.GetText(Number); }

    const InputManager& m_Input;
    UiFont m_Font;
    BookTools m_Tools; // the files in it that GetPackNames has
    ButtonHelp m_Help;

private:
    static constexpr size_t kFramesInFlight = 2;

    struct Pack
    {
        std::string m_Name;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Handle;
    };

    bool Create(void);

    std::vector<Pack> m_Packs;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Place;
    std::vector<std::unique_ptr<tp::tanda::CompositionNode>> m_Roots;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    bool m_bIsThere = false;
    bool m_bCloses = false;
    bool m_bHoldsGame = false;
    bool m_bHasFailed = false;
};
