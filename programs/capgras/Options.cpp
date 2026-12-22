#include "Options.h"

#include <algorithm>
#include <cstdlib>

#include "game/CTitleTask.h"

/** @brief A word of the command line and what it stands for. */
template <typename T>
struct NamedValue
{
    const char* m_Name;
    T m_Value;
};

static constexpr NamedValue<TitleMenuRootSequence::StartMode> kStartModes[] = {
    { "logos", TitleMenuRootSequence::StartMode::Logos },
    { "title", TitleMenuRootSequence::StartMode::PressAnyButton },
    { "menu", TitleMenuRootSequence::StartMode::MainMenu },
};

/** @brief The two 3D scenes of the title, by the ending that brings each. */
static constexpr NamedValue<uint32_t> kScenes[] = {
    { "flower", kEndingD },
    { "weapons", kEndingE },
};

static constexpr NamedValue<TextLanguage> kLanguages[] = {
    { "jp", TextLanguage::Japanese },
    { "en", TextLanguage::English },
    { "fr", TextLanguage::French },
    { "de", TextLanguage::German },
    { "it", TextLanguage::Italian },
    { "es", TextLanguage::Spanish },
    { "cs", TextLanguage::SimplifiedChinese },
    { "ct", TextLanguage::TraditionalChinese },
    { "kr", TextLanguage::Korean },
};

static constexpr NamedValue<tp::hid::KeyCode> kKeyNames[] = {
    { "up", tp::hid::KeyCode::Up },
    { "down", tp::hid::KeyCode::Down },
    { "enter", tp::hid::KeyCode::Enter },
    { "escape", tp::hid::KeyCode::Escape },
};

template <typename T, size_t Count>
static bool ParseName(const NamedValue<T> (&Known)[Count], const std::string& Text, T& Result)
{
    for (const NamedValue<T>& Entry : Known)
    {
        if (Text == Entry.m_Name)
        {
            Result = Entry.m_Value;
            return true;
        }
    }

    return false;
}

/** @brief "300:down,400:enter". */
static bool ParseKeys(const std::string& Text, std::vector<KeyPress>& Result)
{
    static constexpr int32_t kDecimal = 10;

    for (size_t Start = 0; Start < Text.size();)
    {
        const size_t End = std::min(Text.find(',', Start), Text.size());
        const size_t Colon = Text.find(':', Start);
        KeyPress Press = {};

        if (Colon >= End || !ParseName(kKeyNames, Text.substr(Colon + 1, End - Colon - 1), Press.m_Key))
        {
            return false;
        }

        Press.m_Frame = strtoull(Text.c_str() + Start, nullptr, kDecimal);
        Result.push_back(Press);
        Start = End + 1;
    }

    return !Result.empty();
}

const char* Options::GetUsage(void) noexcept
{
    return "capgras [--game <game folder>] [--start logos|title|menu] [--language jp|en|fr|de|it|es|cs|ct|kr]\n"
           "        [--scene flower|weapons]\n"
           "capgras [--game <game folder>] --textures | --texture <PACK> [--first <texture>]\n"
           "The first shows the title screen, the second textures: those the boot has loaded, or a PACK's. There the arrows\n"
           "choose one, Enter shows it alone or all of them, Escape closes the window.\n"
           "--scene shows what stands behind the menu after ending D or E; a new player's menu is on black.\n"
           "For tests: [--no-focus] [--frames <count>] [--capture <out.bmp>] [--capture-frame <number>] [--d3d-debug]\n"
           "           [--keys <frame>:up|down|enter|escape,...]";
}

bool Options::Parse(int32_t Count, char** Arguments)
{
    for (int32_t Index = 1; Index < Count; ++Index)
    {
        const std::string Name = Arguments[Index];

        if (ParseFlag(Name))
        {
            continue;
        }

        ++Index;

        if (Index == Count || !ParseValue(Name, Arguments[Index]))
        {
            return false;
        }
    }

    return true;
}

bool Options::ParseFlag(const std::string& Name)
{
    if (Name == "--d3d-debug")
    {
        m_bDebugLayer = true;
    }
    else if (Name == "--no-focus")
    {
        m_bTakeFocus = false;
    }
    else if (Name == "--textures")
    {
        m_bShowsTextures = true;
    }
    else
    {
        return false;
    }

    return true;
}

bool Options::ParseValue(const std::string& Name, const char* Value)
{
    static constexpr int32_t kDecimal = 10;

    if (Name == "--start")
    {
        return ParseName(kStartModes, Value, m_StartMode);
    }

    if (Name == "--language")
    {
        return ParseName(kLanguages, Value, m_Language);
    }

    if (Name == "--scene")
    {
        return ParseName(kScenes, Value, m_Endings);
    }

    if (Name == "--keys")
    {
        return ParseKeys(Value, m_Keys);
    }

    if (Name == "--game")
    {
        m_GameFolder = std::string(Value) + "/";
    }
    else if (Name == "--texture")
    {
        m_PackName = Value;
        m_bShowsTextures = true;
    }
    else if (Name == "--first")
    {
        m_TextureName = Value;
    }
    else if (Name == "--frames")
    {
        m_FrameCount = strtoull(Value, nullptr, kDecimal);
    }
    else if (Name == "--capture")
    {
        m_CapturePath = Value;
    }
    else if (Name == "--capture-frame")
    {
        m_CaptureFrame = strtoull(Value, nullptr, kDecimal);
    }
    else
    {
        return false;
    }

    return true;
}
