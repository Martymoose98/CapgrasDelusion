#pragma once

#include <array>
#include <memory>

#include "game/AreaPicture.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"

/**
 * @brief Menu number 10: the picture of the small map, whole and over the game, with the name of the place. Without the thing that is the
 * map there is only a text that says so. Everything stands still meanwhile, and the buttons of the menus close it. LargeMapRootSequence in
 * retail (0x14046D2A0, 0x14046D5C0 and 0x14046E3E0, read). Not built: what the player's figure does meanwhile (messages 1004 and 1005).
 */
class LargeMapScreen final : public MenuScreen
{
public:
    static constexpr const char* kPackName = "ui/tanda/large_map/large_map"; // in the widget's parameters

    explicit LargeMapScreen(const InputManager& Input) noexcept : m_Input(Input) {}

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }

    bool IsReady(void) const noexcept override { return m_bHasFailed || m_Root != nullptr; }
    bool IsDone(void) const noexcept override { return m_bHasFailed || (m_bCloses && m_Root != nullptr && m_Root->IsAtMarker("hide")); }
    bool IsClosed(void) const noexcept override { return !m_Packs[Pack_Frame]; }

    /** @brief Whether a key would count now. For tests. */
    bool IsListening(void) const noexcept { return m_Root != nullptr && !m_bCloses && m_Root->IsAtMarker("show"); }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

private:
    static constexpr size_t kFramesInFlight = 2;

    /** @brief Which file is which. */
    enum Pack : size_t
    {
        Pack_Frame,
        Pack_Icons,
        Pack_Shaders,
        Pack_Font,
        Pack_Texts,
        Pack_Place, // only for who has the map
        Pack_Count,
    };

    bool CreatePicture(void);

    /** @brief From the first moment until the menu is gone. */
    void HoldGame(bool IsHeld);

    const InputManager& m_Input;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    int32_t m_Number = AreaMap::kNone; // of the place, or none without its map
    UiFont m_Font;
    CTextDataMan m_Texts;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    AreaPicture m_Picture;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    bool m_bCloses = false;
    bool m_bHoldsGame = false;
    bool m_bHasFailed = false;
};
