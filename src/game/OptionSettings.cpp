#include "game/OptionSettings.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iterator>

#include "game/InputBindings.h"
#include "game/OptionOverlay.h"

static constexpr int32_t kMost = 10; // of every bar
static constexpr int32_t kOn = 6750000;
static constexpr int32_t kOff = 6750100;

static constexpr OptionValue kSwitch[] = { { 0, kOff }, { 1, kOn } };
static constexpr OptionValue kOppositeSwitch[] = { { 0, kOn }, { 1, kOff } };
static constexpr OptionValue kDirection[] = { { 0, 6750200 }, { 1, 6750300 } };

static constexpr OptionValue kStrikesAll[] = { { 0, kOff }, { OptionValue_StrikesAll, kOn } };

static constexpr OptionValue kVoices[] = { { 0, 0 }, { 1, 1 } };
static constexpr OptionValue kLanguages[] = { { 1, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 }, { 5, 4 }, { 6, 5 }, { 7, 6 }, { 8, 7 }, { 9, 8 } };
static constexpr OptionValue kKeyboards[] = { { 0, 30054700 }, { 1, 30054800 }, { 2, 30054900 } };
static constexpr OptionValue kWeaponSwitch[] = { { 0, 30058800 }, { 1, 30058900 } };
static constexpr OptionValue kDecideButton[] = { { 0, 1502100 }, { 1, 1502000 } };

static constexpr OptionValue kWindowModes[] = { { 0, 30067800 }, { 1, 30067900 }, { 2, 30068000 } };

// These go up to the right: what is better or more comes later, though its number is smaller.
static constexpr OptionValue kPresets[] = { { 3, 30068500 }, { 2, 30068400 }, { 1, 30068300 } };
static constexpr OptionValue kFilters[] = { { 4, 30069500 }, { 3, 30069000 }, { 2, 30068900 }, { 1, 30068800 }, { 0, 30068700 } };
static constexpr OptionValue kShadows[] = { { 2, 30069900 }, { 1, 30069800 }, { 0, 30069700 } };
static constexpr OptionValue kDetails[] = { { 0, 30400400 }, { 1, 30400300 }, { 2, 30400200 }, { 3, 30400100 } };

// The last text is the one for two speakers: what is played here is always mixed for those (0x1403C86F0 asks the device, read).
static constexpr OptionValue kOutputs[] = { { 0, 6750400 }, { 4, 30071600 }, { 1, 6750500 } };

// The third one has another name for each of them, and the last is only for one.
static constexpr OptionValue kClothesOfPlayer[] = { { Clothes_Usual, 1520000 },
                                                    { Clothes_Kabuki, 1520100 },
                                                    { Clothes_Samurai, 1520200 },
                                                    { Clothes_Android, 1503200 } };
static constexpr OptionValue kClothesOfAdult[] = { { Clothes_Usual, 1520000 },
                                                   { Clothes_Kabuki, 1520100 },
                                                   { Clothes_Samurai, 1520200 },
                                                   { Clothes_Android, 1503300 } };
static constexpr OptionValue kClothesOfKaine[] = { { Clothes_Usual, 1520000 },
                                                   { Clothes_Kabuki, 1520100 },
                                                   { Clothes_Samurai, 1520200 },
                                                   { Clothes_Android, 1503400 },
                                                   { Clothes_OtherAndroid, 1503500 } };
static constexpr OptionValue kClothesOfEmil[] = { { Clothes_Usual, 1520000 }, { Clothes_Kabuki, 1520100 }, { Clothes_Samurai, 1520200 } };
static constexpr OptionValue kOrbs[] = { { 0, 1501900 }, { 1, 1501800 } };

#define OPTION_AT(Member) static_cast<uint16_t>(offsetof(SystemSaveData, Member)), static_cast<uint8_t>(sizeof(SystemSaveData::Member))
#define OPTION_AT_INDEX(Member, Index) static_cast<uint16_t>(offsetof(SystemSaveData, Member) + (Index)), uint8_t{ 1 }

/** @brief In the order of the lists. The texts' numbers are those of the lists, the places those of the functions named in the header. */
static constexpr OptionField kFields[] = {
    { OptionText_Voice, OptionPage::Language, OptionForm::Language, OPTION_AT(m_VoiceLanguage), 0, kVoices },
    { OptionText_Text, OptionPage::Language, OptionForm::Language, OPTION_AT(m_TextLanguage), 0, kLanguages },
    { 30053000, OptionPage::Language, OptionForm::Text, OPTION_AT(m_HasSubtitles), 0, kSwitch },
    { 30053100, OptionPage::Language, OptionForm::Text, OPTION_AT(m_KeyboardLayout), 0, kKeyboards },

    { 30056100, OptionPage::Game, OptionForm::Text, OPTION_AT(m_Vibrates), 0, kSwitch },
    { OptionText_HidesHud, OptionPage::Game, OptionForm::Text, OPTION_AT(m_HidesHud), 0, kSwitch },
    { 30056200, OptionPage::Game, OptionForm::Text, OPTION_AT(m_ShowsPlayerGauges), 0, kSwitch },
    { 30056300, OptionPage::Game, OptionForm::Text, OPTION_AT(m_ShowsEnemyGauges), 0, kSwitch },
    { 30056400, OptionPage::Game, OptionForm::Text, OPTION_AT(m_ShowsBossGauge), 0, kSwitch },
    { 30056500, OptionPage::Game, OptionForm::Text, OPTION_AT(m_ShowsTextLog), 0, kSwitch },
    { 30056600, OptionPage::Game, OptionForm::Text, OPTION_AT(m_ShowsCombo), 0, kSwitch },
    { 30056700, OptionPage::Game, OptionForm::Text, OPTION_AT(m_ShowsSmallMap), 0, kSwitch },
    { 1503800, OptionPage::Game, OptionForm::Text, OPTION_AT(m_HidesTargetMark), 0, kOppositeSwitch },
    { 30056900, OptionPage::Game, OptionForm::Text, OPTION_AT(m_PlaysWithoutFocus), 0, kSwitch },
    { 1506500, OptionPage::Game, OptionForm::Text, OPTION_AT(m_DashesByItself), 0, kSwitch },
    { 30057000, OptionPage::Game, OptionForm::Text, OPTION_AT(m_SwitchesWeaponsQuickly), 0, kWeaponSwitch },
    { 1500900, OptionPage::Game, OptionForm::Text, OPTION_AT(m_DecidesWithA), 0, kDecideButton },
    { OptionText_FriendlyFire, OptionPage::Game, OptionForm::Text, OPTION_AT(m_StrikesAll), 0, kStrikesAll }, // ours

    { 30059300, OptionPage::Camera, OptionForm::Text, OPTION_AT(m_InvertsCameraYaw), 0, kDirection },
    { 30059400, OptionPage::Camera, OptionForm::Text, OPTION_AT(m_InvertsCameraPitch), 0, kDirection },
    { 30059500, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraDistance), 1, {} },
    { 30059600, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraFightDistance), 1, {} },
    { 30059700, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraYawSpeed), 1, {} },
    { 30059800, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraPitchSpeed), 1, {} },
    { 30063000, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraMagicYawSpeed), 1, {} },
    { 30063100, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraMagicPitchSpeed), 1, {} },
    { 30060100, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraYawRate), 1, {} },
    { 30060200, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraPitchRate), 1, {} },
    { 30059900, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraFollowRate), 1, {} },
    { 30060000, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraHeightRate), 1, {} },
    { 30060300, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraSwingSpeed), 1, {} },
    { 1504900, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraSwingDelay), 1, {} },
    { 30060400, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraBossSpeed), 1, {} },
    { 30060500, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraSearchSpeed), 1, {} },
    { 30060600, OptionPage::Camera, OptionForm::Bar, OPTION_AT(m_CameraLockOnSpeed), 1, {} },
    { 30060700, OptionPage::Camera, OptionForm::Text, OPTION_AT(m_CameraShakes), 0, kSwitch },
    { 30060800, OptionPage::Camera, OptionForm::Text, OPTION_AT(m_CameraTurningPulls), 0, kSwitch },
    { OptionText_CameraStick, OptionPage::Camera, OptionForm::Text, OPTION_AT(m_ExchangesSticks), 0, {} },

    { OptionText_Brightness, OptionPage::Screen, OptionForm::Bar, OPTION_AT(m_Brightness), 0, {} },
    { 30063600, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_WindowMode), 0, kWindowModes },
    { OptionText_Preset, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_GraphicsPreset), 0, kPresets },
    { 30063800, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_HasAntiAliasing), 0, kSwitch },
    { 30063900, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_TextureFilter), 0, kFilters },
    { 30064000, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_ShadowQuality), 0, kShadows },
    { 30064100, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_HasAmbientOcclusion), 0, kSwitch },
    { 30064200, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_HasReflections), 0, kSwitch },
    { 30400000, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_Detail), 0, kDetails },
    { 30510000, OptionPage::Screen, OptionForm::Text, OPTION_AT(m_HasDynamicResolution), 0, kSwitch },

    { 30070100, OptionPage::Sound, OptionForm::Bar, OPTION_AT(m_MusicVolume), 0, {} },
    { 30070200, OptionPage::Sound, OptionForm::Bar, OPTION_AT(m_EffectVolume), 0, {} },
    { 30070700, OptionPage::Sound, OptionForm::Bar, OPTION_AT(m_SystemVolume), 0, {} },
    { 30070300, OptionPage::Sound, OptionForm::Bar, OPTION_AT(m_VoiceVolume), 0, {} },
    { 30070400, OptionPage::Sound, OptionForm::Text, OPTION_AT(m_SoundOutput), 0, kOutputs },
    { OptionText_InactiveSound, OptionPage::Sound, OptionForm::Text, OPTION_AT(m_SoundsWithoutFocus), 0, kSwitch },
    { OptionText_OtherMusic, OptionPage::Sound, OptionForm::Text, OPTION_AT(m_HasTitleMusic), 0, kSwitch },

    { OptionText_AutoBattle, OptionPage::AutoBattle, OptionForm::Text, OPTION_AT(m_HasAutoBattle), 0, kSwitch },
    { 30073000, OptionPage::AutoBattle, OptionForm::Text, OPTION_AT_INDEX(m_AutoBattle, AutoBattle_Items), 0, kSwitch },
    { 30073100, OptionPage::AutoBattle, OptionForm::Text, OPTION_AT_INDEX(m_AutoBattle, AutoBattle_Attack), 0, kSwitch },
    { 30073500, OptionPage::AutoBattle, OptionForm::Text, OPTION_AT_INDEX(m_AutoBattle, AutoBattle_WeaponSwitch), 0, kSwitch },
    { OptionText_AutoMagic, OptionPage::AutoBattle, OptionForm::Text, OPTION_AT_INDEX(m_AutoBattle, AutoBattle_Magic), 0, kSwitch },
    { 30073400, OptionPage::AutoBattle, OptionForm::Text, OPTION_AT_INDEX(m_AutoBattle, AutoBattle_Guard), 0, kSwitch },

    { 1502400, OptionPage::Clothes, OptionForm::Text, offsetof(SystemSaveData, m_Clothes[0]), sizeof(uint32_t), 0, kClothesOfPlayer },
    { 1502500, OptionPage::Clothes, OptionForm::Text, offsetof(SystemSaveData, m_Clothes[1]), sizeof(uint32_t), 0, kClothesOfAdult },
    { 1502600, OptionPage::Clothes, OptionForm::Text, offsetof(SystemSaveData, m_Clothes[2]), sizeof(uint32_t), 0, kClothesOfKaine },
    { 1502700, OptionPage::Clothes, OptionForm::Text, OPTION_AT(m_EmilsClothes), 0, kClothesOfEmil },
    { OptionText_Orbs, OptionPage::Clothes, OptionForm::Text, OPTION_AT(m_HasEmilsOrbs), 0, kOrbs },
};

#undef OPTION_AT_INDEX
#undef OPTION_AT

const char* GetOwnOptionText(int32_t Number) noexcept
{
    switch (Number)
    {
    case OptionText_FriendlyFire:
        return "Treacherous Bastard";
    case OptionText_PlayKaine:
        return "Play Kaine";
    default:
        return nullptr;
    }
}

std::span<const OptionField> GetOptionFields(void) noexcept
{
    return kFields;
}

const OptionField* FindOptionField(int32_t NameText) noexcept
{
    const auto Found = std::ranges::find(kFields, NameText, &OptionField::m_NameText);

    return Found != std::end(kFields) ? Found : nullptr;
}

int32_t GetOption(const SystemSaveData& Settings, const OptionField& Field) noexcept
{
    const uint8_t* const pPlace = reinterpret_cast<const uint8_t*>(&Settings) + Field.m_Place;

    if (Field.m_Size == 1)
    {
        return *pPlace;
    }

    int32_t Value = 0;
    memcpy(&Value, pPlace, sizeof(Value));

    return Value;
}

static void PutOption(SystemSaveData& Settings, const OptionField& Field, int32_t Value) noexcept
{
    uint8_t* const pPlace = reinterpret_cast<uint8_t*>(&Settings) + Field.m_Place;

    if (Field.m_Size == 1)
    {
        *pPlace = static_cast<uint8_t>(Value);
    }
    else
    {
        memcpy(pPlace, &Value, sizeof(Value));
    }

    // Magic has two places, which always change together.
    if (Field.m_NameText == OptionText_AutoMagic)
    {
        Settings.m_AutoBattle[AutoBattle_OtherMagic] = static_cast<uint8_t>(Value);
    }
}

int32_t FindOptionValue(const SystemSaveData& Settings, const OptionField& Field) noexcept
{
    const auto Found = std::ranges::find(Field.m_Values, GetOption(Settings, Field), &OptionValue::m_Value);

    return Found != Field.m_Values.end() ? static_cast<int32_t>(Found - Field.m_Values.begin()) : -1;
}

/** @brief The rows that a pad held in one hand leaves no choice for: all that turn the camera. 0x1404941E0 (read). */
static bool IsFixedByPadLayout(const SystemSaveData& Settings, const OptionField& Field) noexcept
{
    static constexpr uint8_t kLastOneHanded = 6; // from 1 on
    static constexpr int32_t kTurning[] = { 30059300, 30059400, 30059700, 30059800, 30063000,
                                            30063100, 30060100, 30060200, 30059900, 30060000 };

    const bool IsOneHanded = Settings.m_PadLayout >= 1 && Settings.m_PadLayout <= kLastOneHanded;

    return IsOneHanded && std::ranges::find(kTurning, Field.m_NameText) != std::end(kTurning);
}

/** @brief The parts of the picture over a map, which one switch turns off together. */
static bool IsPartOfHud(const OptionField& Field) noexcept
{
    static constexpr int32_t kParts[] = { 30056200, 30056300, 30056400, 30056500, 30056600, 30056700, 1503800 };

    return std::ranges::find(kParts, Field.m_NameText) != std::end(kParts);
}

/** @brief Whether the player has what a value stands for: clothes have to be found or bought. 0x1403B3C60 (read). */
static bool HasOptionValue(const SystemSaveData& Settings, const OptionField& Field, int32_t Value) noexcept
{
    if (Field.m_Page != OptionPage::Clothes || Value == Clothes_Usual)
    {
        return true;
    }

    if (Field.m_NameText == OptionText_Orbs)
    {
        return Settings.m_HasClothes[Clothes_Kabuki] != 0 || Settings.m_HasClothes[Clothes_Samurai] != 0;
    }

    return Settings.m_HasClothes[Value] != 0;
}

bool CanChangeOption(const SystemSaveData& Settings, const OptionField& Field, bool IsLeft, bool IsFromHome) noexcept
{
    if (Field.m_Page == OptionPage::Clothes)
    {
        const auto Has = [&](const OptionValue& Value) { return HasOptionValue(Settings, Field, Value.m_Value); };

        return std::ranges::count_if(Field.m_Values, Has) > 1;
    }

    const bool IsTitlesOnly =
        Field.m_NameText == OptionText_Voice || Field.m_NameText == OptionText_Text || Field.m_NameText == OptionText_OtherMusic;

    if ((IsTitlesOnly && IsFromHome) || (IsPartOfHud(Field) && Settings.m_HidesHud != 0) || IsFixedByPadLayout(Settings, Field))
    {
        return false;
    }

    if (Field.m_Page == OptionPage::AutoBattle)
    {
        return Field.m_NameText == OptionText_AutoBattle ? Settings.m_Difficulty == 0 : Settings.m_HasAutoBattle != 0;
    }

    if (Field.m_Form == OptionForm::Bar)
    {
        const int32_t Value = GetOption(Settings, Field);

        return IsLeft ? Value > Field.m_Least : Value < kMost;
    }

    return true;
}

/** @brief What goes with a choice of the graphics: 0x140491210 (read). Each but these makes it the player's own. */
static void ApplyPreset(SystemSaveData& Settings) noexcept
{
    struct Preset
    {
        uint8_t m_HasAntiAliasing;
        uint8_t m_TextureFilter;
        uint8_t m_ShadowQuality;
        uint8_t m_HasAmbientOcclusion;
        uint8_t m_HasReflections;
        uint32_t m_Detail;
    };

    static constexpr Preset kHigh = { 1, 1, 0, 1, 1, 2 };
    static constexpr Preset kMiddle = { 1, 2, 0, 1, 1, 1 };
    static constexpr Preset kLow = { 0, 3, 2, 0, 0, 0 };

    const Preset& Chosen = Settings.m_GraphicsPreset == 1 ? kHigh : Settings.m_GraphicsPreset == 2 ? kMiddle : kLow;
    Settings.m_HasAntiAliasing = Chosen.m_HasAntiAliasing;
    Settings.m_TextureFilter = Chosen.m_TextureFilter;
    Settings.m_ShadowQuality = Chosen.m_ShadowQuality;
    Settings.m_HasAmbientOcclusion = Chosen.m_HasAmbientOcclusion;
    Settings.m_HasReflections = Chosen.m_HasReflections;
    Settings.m_HasDynamicResolution = 0;
    Settings.m_Detail = Chosen.m_Detail;
}

void ChangeOption(SystemSaveData& Settings, const OptionField& Field, bool IsLeft) noexcept
{
    static constexpr int32_t kWindowMode = 30063600;

    const int32_t Step = IsLeft ? -1 : 1;

    if (Field.m_Form == OptionForm::Bar || Field.m_Values.empty())
    {
        const int32_t Value = GetOption(Settings, Field);
        PutOption(Settings, Field, Field.m_Form == OptionForm::Bar ? Value + Step : Value == 0);
        return;
    }

    // One that is in no list, as the player's own graphics, leads to the nearest end.
    const auto Count = static_cast<int32_t>(Field.m_Values.size());
    const int32_t Place = FindOptionValue(Settings, Field);
    int32_t Next = Place < 0 ? (IsLeft ? 0 : Count - 1) : (Place + Step + Count) % Count;

    // The first value is always there, so this ends.
    while (!HasOptionValue(Settings, Field, Field.m_Values[static_cast<size_t>(Next)].m_Value))
    {
        Next = (Next + Step + Count) % Count;
    }

    PutOption(Settings, Field, Field.m_Values[static_cast<size_t>(Next)].m_Value);

    if (Field.m_NameText == OptionText_Preset)
    {
        ApplyPreset(Settings);
    }
    else if (Field.m_Page == OptionPage::Screen && Field.m_NameText != kWindowMode)
    {
        Settings.m_GraphicsPreset = 0;
    }
}

/** @brief The part of the settings from the first button to the last key. */
static constexpr size_t kButtonsStart = offsetof(SystemSaveData, m_ActionButtons);
static constexpr size_t kButtonsEnd = offsetof(SystemSaveData, m_OtherKeys) + sizeof(SystemSaveData::m_OtherKeys);

/** @brief 0x140494A70 (read): with a way to hold the pad that is for one hand comes the stick of that hand. */
static void CopyControls(const SystemSaveData& From, SystemSaveData& To) noexcept
{
    static constexpr uint8_t kFirstOfRightHand = 4;
    static constexpr uint8_t kLastOfRightHand = 6;
    static constexpr uint8_t kOwn = 7;

    if (From.m_PadLayout != kOwn && From.m_PadLayout != To.m_PadLayout)
    {
        To.m_ExchangesSticks = From.m_PadLayout >= kFirstOfRightHand && From.m_PadLayout <= kLastOfRightHand ? 1 : 0;
    }

    To.m_PadLayout = From.m_PadLayout;
    std::ranges::copy(From.m_ActionButtons, std::begin(To.m_ActionButtons));
    std::ranges::copy(From.m_ActionKeys, std::begin(To.m_ActionKeys));
    std::ranges::copy(From.m_WalkKeys, std::begin(To.m_WalkKeys));
    std::ranges::copy(From.m_OtherKeys, std::begin(To.m_OtherKeys));
    To.m_SwitchButton = From.m_SwitchButton;
    To.m_SwitchKey = From.m_SwitchKey;
}

bool IsOptionPageChanged(OptionPage Page, const SystemSaveData& Left, const SystemSaveData& Right) noexcept
{
    if (Page == OptionPage::Controls)
    {
        const auto* const pLeft = reinterpret_cast<const uint8_t*>(&Left);
        const auto* const pRight = reinterpret_cast<const uint8_t*>(&Right);

        // The usual button can be there as 0 or by its own number.
        const bool HasSameSwitch =
            InputBindings::ReadSwitchButton(Left.m_SwitchButton) == InputBindings::ReadSwitchButton(Right.m_SwitchButton) &&
            InputBindings::ReadSwitchKey(Left.m_SwitchKey) == InputBindings::ReadSwitchKey(Right.m_SwitchKey);

        return Left.m_PadLayout != Right.m_PadLayout || !HasSameSwitch ||
               !std::equal(pLeft + kButtonsStart, pLeft + kButtonsEnd, pRight + kButtonsStart);
    }

    if (Page == OptionPage::Screen && (Left.m_WindowWidth != Right.m_WindowWidth || Left.m_WindowHeight != Right.m_WindowHeight))
    {
        return true;
    }

    if (Page == OptionPage::Difficulty)
    {
        return Left.m_Difficulty != Right.m_Difficulty;
    }

    return std::ranges::any_of(kFields, [&](const OptionField& Field)
                               { return Field.m_Page == Page && GetOption(Left, Field) != GetOption(Right, Field); });
}

void CopyOptionPage(OptionPage Page, const SystemSaveData& From, SystemSaveData& To) noexcept
{
    if (Page == OptionPage::Difficulty)
    {
        To.m_Difficulty = From.m_Difficulty;
        To.m_HasAutoBattle = From.m_Difficulty != 0 ? 0 : To.m_HasAutoBattle; // it is for the easiest only
        return;
    }

    if (Page == OptionPage::Controls)
    {
        CopyControls(From, To);
        return;
    }

    if (Page == OptionPage::Screen)
    {
        To.m_WindowWidth = From.m_WindowWidth;
        To.m_WindowHeight = From.m_WindowHeight;
    }

    // On another keyboard the keys stay where they are, so their numbers change. 0x140495180 (read).
    if (Page == OptionPage::Language && From.m_KeyboardLayout != To.m_KeyboardLayout)
    {
        for (size_t Row = 0; Row < kOptionKeyCount; ++Row)
        {
            uint8_t& Key = *FindOptionKey(To, Row);
            Key = MoveKeyToKeyboard(Key, To.m_KeyboardLayout, From.m_KeyboardLayout);
        }

        // The usual one, which is 0, lies in the same place on all three.
        if (To.m_SwitchKey != 0)
        {
            const uint8_t Key = MoveKeyToKeyboard(InputBindings::ReadSwitchKey(To.m_SwitchKey), To.m_KeyboardLayout, From.m_KeyboardLayout);
            To.m_SwitchKey = InputBindings::StoreSwitchKey(Key);
        }
    }

    for (const OptionField& Field : kFields)
    {
        if (Field.m_Page == Page)
        {
            PutOption(To, Field, GetOption(From, Field));
        }
    }
}

void ResetOptionPage(OptionPage Page, const SystemSaveData& NewPlayer, SystemSaveData& Settings, bool IsFromHome) noexcept
{
    const uint8_t OtherMusic = Settings.m_HasTitleMusic;
    const uint32_t Voice = Settings.m_VoiceLanguage;
    const uint32_t Text = Settings.m_TextLanguage;

    CopyOptionPage(Page, NewPlayer, Settings);

    if (Page == OptionPage::Controls)
    {
        Settings.m_ExchangesSticks = 0;

        for (size_t Row = 0; Row < kOptionKeyCount; ++Row)
        {
            uint8_t& Key = *FindOptionKey(Settings, Row);
            Key = MoveKeyToKeyboard(Key, 0, Settings.m_KeyboardLayout);
        }
    }

    // What the home cannot change it does not reset either.
    if (IsFromHome)
    {
        Settings.m_HasTitleMusic = OtherMusic;
        Settings.m_VoiceLanguage = Voice;
        Settings.m_TextLanguage = Text;
    }
}
