#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/TextPictures.h"

/**
 * @brief The pictures of buttons and keys inside texts. A text only has a number for what is to be done; which button that is comes from
 * the player's settings, and whether it is one of the pad or of the keyboard from what was used last. After 0x14008ED80, 0x14008F9A0 and
 * 0x14008EF80 (read); the name is ours.
 */
class ButtonSigns final : public tp::tanda::TextPictures
{
public:
    static constexpr const char* kPackName = "ui/ui_common_param";
    static constexpr const char* kKeysPackName = "param/xon/key_config";

    static constexpr size_t kActionCount = 15;
    static constexpr size_t kOtherKeyCount = 11; // walking and what the pad has no button for

    /** @brief Which button does what. The numbers of the keys are those of KeyCode. */
    struct Settings
    {
        std::array<uint8_t, kActionCount> m_PadButtons = {};
        std::array<uint8_t, kActionCount> m_Keys = {};
        std::array<uint8_t, kOtherKeyCount> m_OtherKeys = {};
    };

    static ButtonSigns& GetInstance(void);

    /** @brief The PACKs must stay until Finalize. The settings are those of a new system save unless SetSettings was there before. */
    void SetFiles(const tp::res::ResourcePack& Signs, const tp::res::ResourcePack& Keys);
    void Finalize(void) noexcept;

    void SetSettings(const Settings& Value) noexcept;
    const Settings& GetSettings(void) const noexcept { return m_Settings; }

    /** @brief A new player's, and the buttons of the ways to hold a pad that the game comes with, from the file. */
    static constexpr size_t kLayoutCount = 7;

    const Settings& GetUsualSettings(void) const noexcept { return m_Usual; }
    const std::array<uint8_t, kActionCount>& GetLayout(size_t Layout) const noexcept
    {
        return Layout > 0 && Layout < kLayoutCount ? m_Layouts[Layout] : m_Usual.m_PadButtons;
    }

    /** @brief The number of a button of the pad, by the settings' number of the button. The table at 0x14008ED34 (read). */
    static uint32_t GetSignOfButton(uint8_t Button) noexcept;

    /** @brief The name of the picture in the UI's common files; null for a number that means nothing. */
    const char* FindName(uint32_t Sign) const noexcept;

    /** @brief The number of a button of the pad, or of a key, for an action: what FindName would go on with. 0x14008EC00 (read). */
    uint32_t GetSignOfAction(size_t Action) const noexcept;

    /**
     * @brief The number of a button by its place among the pad's signs: 0 decides, 1 goes back; who plays with keyboard and mouse gets the
     * sign for what does the same there. In 0x1400C05FF (read).
     */
    uint32_t GetSignOfPlace(uint32_t Place) const noexcept;

    /** @brief What a text has for a picture: the character 1 and the sign's number as a character. 0x1407B5F90 (read). */
    static void Append(std::string& Text, uint32_t Sign);

    Picture Find(uint32_t Sign) const override;
    uint32_t GetRevision(void) const noexcept override;

private:
    static constexpr size_t kPadSignCount = 25;
    static constexpr size_t kPadGroupCount = 4;
    static constexpr size_t kKeySignCount = 110;
    static constexpr size_t kMouseSignCount = 5;

    /** @brief A name in a parameter file. */
    struct Name
    {
        tp::fnd::RelPtr<char> m_Text;
        uint32_t m_Unknown;
    };

    static_assert(sizeof(Name) == 8);

    /** @brief The payloads of ui_keyhelp_param, ui_keyboard_icon_param (without the exceptions behind it) and ui_mouse_icon_param. */
    struct PadSigns
    {
        static constexpr uint32_t kTypeId = 0xA6ECA4C2;

        Name m_Names[kPadGroupCount][kPadSignCount];
    };

    struct KeySigns
    {
        static constexpr uint32_t kTypeId = 0x94405099;

        Name m_Names[kKeySignCount];
    };

    struct MouseSigns
    {
        static constexpr uint32_t kTypeId = 0xD042FAD9;

        Name m_Names[kMouseSignCount];
    };

    ButtonSigns(void) = default;

    uint32_t GetSignOfMagic(uint32_t Magic) const noexcept;

    const PadSigns* m_pPad = nullptr;
    const KeySigns* m_pKeys = nullptr;
    const MouseSigns* m_pMouse = nullptr;
    /** @brief What a save has for a button or a key that nobody chose. */
    static constexpr uint8_t kUsual = 0xFF;

    static constexpr Settings MakeUsual(void) noexcept
    {
        Settings All;
        All.m_PadButtons.fill(kUsual);
        All.m_Keys.fill(kUsual);
        All.m_OtherKeys.fill(kUsual);

        return All;
    }

    Settings m_Settings;
    Settings m_Usual = MakeUsual(); // until the files say what the usual ones are
    std::array<std::array<uint8_t, kActionCount>, kLayoutCount> m_Layouts = {};
    bool m_bHasSettings = false;
};
