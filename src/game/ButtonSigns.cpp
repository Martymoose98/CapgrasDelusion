#include "game/ButtonSigns.h"

#include "game/CPlayerParam.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "game/InputManager.h"
#include "libtp/fnd/Hash.h"
#include "libtp/tanda/Node.h"
#include "libtp/xon/ResXon.h"

// What the numbers in the texts stand for, from where on (0x14008F9A0, read).
static constexpr uint32_t kFirstPadSign = 100;      // a certain button of the pad
static constexpr uint32_t kFirstAction = 125;       // the button for an action
static constexpr uint32_t kFirstOtherKey = 140;     // the key for something the pad has no button for
static constexpr uint32_t kFirstMagic = 151;        // the button on which a magic lies
static constexpr uint32_t kFirstMouseSign = 163;
static constexpr uint32_t kMenuSign = 168;
static constexpr uint32_t kFirstHeldMagic = 169;    // the same as from 151 on, but as what is held with the mouse
static constexpr uint32_t kWalkStickSign = 181;
static constexpr uint32_t kLookStickSign = 182;
static constexpr uint32_t kFirstDeskSign = 183;     // like the pad's, for keyboard and mouse
static constexpr uint32_t kFirstKey = 244;          // a certain key

// Some of the pad's.
static constexpr uint32_t kLeftShoulderSign = 106;
static constexpr uint32_t kRightShoulderSign = 107;
static constexpr uint32_t kLeftStickSign = 108;
static constexpr uint32_t kRightStickSign = 109;
static constexpr uint32_t kNoSign = 124;            // a picture of its own
static constexpr uint32_t kNothing = 0xFFFFFFFF;

/** @brief In ui_keyhelp_param: for an Xbox pad, for a PlayStation's, for an Xbox pad again, which the PC takes, and for the keyboard. */
static constexpr size_t kPadGroup = 2;
static constexpr size_t kDeskGroup = 3;

static constexpr size_t kMenuButton = 13;
static constexpr uint32_t kEscapeKey = 104;

/** @brief The order of the magics from 151 on. */
static constexpr uint32_t kMagics[] = { 2, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
static constexpr uint32_t kMagicCount = static_cast<uint32_t>(std::size(kMagics));

/** @brief The settings of a new system save in keyconf_param.bxon: buttons, and then keys. 0x1403B3360 and 0x1403B3240 (read). */
struct KeyConfigTypeParam
{
    static constexpr uint32_t kTypeId = 0xB1AC210B;

    static constexpr size_t kKinds = 8; // the usual one, three for the left hand, three for the right one, and one that nobody asks for

    uint8_t m_PadButtons[kKinds][ButtonSigns::kActionCount];
    uint8_t m_Keys[ButtonSigns::kActionCount];       // +0x78
    uint8_t m_OtherKeys[ButtonSigns::kOtherKeyCount];
};

static_assert(offsetof(KeyConfigTypeParam, m_Keys) == 0x78 && offsetof(KeyConfigTypeParam, m_OtherKeys) == 0x87);

template <typename T>
static const T* FindPayload(const tp::res::ResourcePack& Pack, const char* File) noexcept
{
    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(Pack.Find(tp::fnd::HashTextPtr(File)));
    const T* const pPayload = pFile != nullptr ? pFile->GetPayload<T>() : nullptr;

    if (pPayload == nullptr)
    {
        capgras::Log("%s: no %s for the signs of the buttons", Pack.GetName().GetText(), File);
    }

    return pPayload;
}

ButtonSigns& ButtonSigns::GetInstance(void)
{
    static ButtonSigns s_Instance;

    return s_Instance;
}

void ButtonSigns::SetFiles(const tp::res::ResourcePack& Signs, const tp::res::ResourcePack& Keys)
{
    m_pPad = FindPayload<PadSigns>(Signs, "ui_keyhelp_param.bxon");
    m_pKeys = FindPayload<KeySigns>(Signs, "ui_keyboard_icon_param.bxon");
    m_pMouse = FindPayload<MouseSigns>(Signs, "ui_mouse_icon_param.bxon");
    const auto* const pDefaults = FindPayload<KeyConfigTypeParam>(Keys, "keyconf_param.bxon");

    if (pDefaults != nullptr)
    {
        for (size_t Layout = 0; Layout < kLayoutCount; ++Layout)
        {
            std::ranges::copy(pDefaults->m_PadButtons[Layout], m_Layouts[Layout].begin());
        }

        m_Usual.m_PadButtons = m_Layouts[0];
        std::copy(std::begin(pDefaults->m_Keys), std::end(pDefaults->m_Keys), m_Usual.m_Keys.begin());
        std::copy(std::begin(pDefaults->m_OtherKeys), std::end(pDefaults->m_OtherKeys), m_Usual.m_OtherKeys.begin());
        SetSettings(m_bHasSettings ? m_Settings : m_Usual);
    }

    tp::tanda::SetTextPictures(this);
}

void ButtonSigns::Finalize(void) noexcept
{
    tp::tanda::SetTextPictures(nullptr);
    m_pPad = nullptr;
    m_pKeys = nullptr;
    m_pMouse = nullptr;
}

/** @brief A new player's save has 0xFF for every button and key, which stands for the usual ones; a single one is a button for nothing. */
void ButtonSigns::SetSettings(const Settings& Value) noexcept
{
    const auto Choose = [](const auto& Given, const auto& Usual)
    { return std::ranges::all_of(Given, [](uint8_t Button) { return Button == kUsual; }) ? Usual : Given; };

    m_Settings.m_PadButtons = Choose(Value.m_PadButtons, m_Usual.m_PadButtons);
    m_Settings.m_Keys = Choose(Value.m_Keys, m_Usual.m_Keys);
    m_Settings.m_OtherKeys = Choose(Value.m_OtherKeys, m_Usual.m_OtherKeys);
    m_bHasSettings = true;
}

uint32_t ButtonSigns::GetSignOfButton(uint8_t Button) noexcept
{
    static constexpr uint32_t kSigns[] = { 118, 119, 117, 116, 103, 100, 102, 101, 113, 112, 106, 107, 104, 105, 110, 111 };
    static constexpr uint8_t kNoButton = 0xFF;

    if (Button == kNoButton)
    {
        return kNoSign;
    }

    return Button < std::size(kSigns) ? kSigns[Button] : kNothing;
}

uint32_t ButtonSigns::GetSignOfAction(size_t Action) const noexcept
{

    if (Action >= kActionCount)
    {
        return kNothing;
    }

    if (!InputManager::GetInstance().IsPadInUse())
    {
        const uint8_t Key = m_Settings.m_Keys[Action];

        return Key < kKeySignCount ? kFirstKey + Key : kNothing;
    }

    return GetSignOfButton(m_Settings.m_PadButtons[Action]);
}

uint32_t ButtonSigns::GetSignOfPlace(uint32_t Place) const noexcept
{
    const InputManager& Input = InputManager::GetInstance();

    if (Place >= kPadSignCount)
    {
        return kNothing;
    }

    // FindName exchanges the first two of the desk's itself.
    if (!Input.IsPadInUse())
    {
        return kFirstDeskSign + Place;
    }

    return kFirstPadSign + (Place < 2 && !Input.DecidesWithA() ? 1 - Place : Place);
}

/** @brief A magic lies on one of four buttons, or on none. 0x140090070 (read). */
uint32_t ButtonSigns::GetSignOfMagic(uint32_t Magic) const noexcept
{
    static constexpr size_t kFirstMagicAction = 4;

    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    const bool IsKaine = Data.m_bIsKaineStory == 1 || CPlayerParam::GetPlayedNumber() != 0;
    const auto& Slots = IsKaine ? Data.m_KaineMagicSlots : Data.m_MagicSlots;
    uint32_t Sign = kNoSign;

    for (size_t Slot = 0; Slot < std::size(Slots); ++Slot)
    {
        Sign = Slots[Slot] == static_cast<int32_t>(Magic) ? GetSignOfAction(kFirstMagicAction + Slot) : Sign;
    }

    return Sign;
}

const char* ButtonSigns::FindName(uint32_t Sign) const noexcept
{
    if (Sign == kNothing || Sign < kFirstPadSign || m_pPad == nullptr || m_pKeys == nullptr || m_pMouse == nullptr)
    {
        return nullptr;
    }

    if (Sign >= kFirstKey)
    {
        // Retail has other pictures for some keys of two more kinds of keyboards (0x1411FE000), which are not built.
        const uint32_t Key = Sign - kFirstKey;

        return Key < kKeySignCount ? m_pKeys->m_Names[Key].m_Text.Get() : nullptr;
    }

    if (Sign >= kFirstDeskSign)
    {
        // The first two are for deciding and going back; the setting that exchanges them counts here, too.
        const uint32_t Index = Sign - kFirstDeskSign;
        const uint32_t Shown = Index < 2 && !InputManager::GetInstance().DecidesWithA() ? 1 - Index : Index;

        return Shown < kPadSignCount ? m_pPad->m_Names[kDeskGroup][Shown].m_Text.Get() : nullptr;
    }

    if (Sign < kFirstAction)
    {
        return m_pPad->m_Names[kPadGroup][Sign - kFirstPadSign].m_Text.Get();
    }

    if (Sign < kFirstOtherKey)
    {
        return FindName(GetSignOfAction(Sign - kFirstAction));
    }

    if (Sign < kFirstMagic)
    {
        return FindName(kFirstKey + m_Settings.m_OtherKeys[Sign - kFirstOtherKey]);
    }

    if (Sign < kFirstMagic + kMagicCount)
    {
        return FindName(GetSignOfMagic(kMagics[Sign - kFirstMagic]));
    }

    if (Sign < kMenuSign)
    {
        return m_pMouse->m_Names[Sign - kFirstMouseSign].m_Text.Get();
    }

    if (Sign == kMenuSign)
    {
        return InputManager::GetInstance().IsPadInUse() ? m_pPad->m_Names[kPadGroup][kMenuButton].m_Text.Get()
                                                        : FindName(kFirstKey + kEscapeKey);
    }

    if (Sign < kFirstHeldMagic + kMagicCount)
    {
        static constexpr uint32_t kLeftHeld = kFirstMouseSign + 4;
        static constexpr uint32_t kRightHeld = kFirstMouseSign + 3;

        const uint32_t Button = GetSignOfMagic(kMagics[Sign - kFirstHeldMagic]);

        return Button == kLeftShoulderSign ? FindName(kLeftHeld) : Button == kRightShoulderSign ? FindName(kRightHeld) : nullptr;
    }

    // A setting exchanges the two sticks (0x1411FE0EE, read); it is not built.
    return Sign == kWalkStickSign ? FindName(kLeftStickSign) : Sign == kLookStickSign ? FindName(kRightStickSign) : nullptr;
}

tp::tanda::TextPictures::Picture ButtonSigns::Find(uint32_t Sign) const
{
    const char* const pName = FindName(Sign);

    return pName != nullptr ? tp::tanda::FindCommonPicture(tp::fnd::HashText(pName)) : Picture();
}

uint32_t ButtonSigns::GetRevision(void) const noexcept
{
    return InputManager::GetInstance().IsPadInUse() ? 1 : 0;
}

void ButtonSigns::Append(std::string& Text, uint32_t Sign)
{
    static constexpr char kPicture = '\x01';
    static constexpr uint32_t kFirstOfTwoBytes = 0x80;
    static constexpr uint32_t kFirstOfThreeBytes = 0x800;
    static constexpr uint32_t kTailBits = 6;
    static constexpr uint32_t kTailMask = 0x3F;

    if (Sign == 0 || Sign >= kFirstOfThreeBytes)
    {
        return;
    }

    Text += kPicture;

    if (Sign < kFirstOfTwoBytes)
    {
        Text += static_cast<char>(Sign);
        return;
    }

    Text += static_cast<char>(0xC0 | (Sign >> kTailBits));
    Text += static_cast<char>(0x80 | (Sign & kTailMask));
}
