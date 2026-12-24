#include "Options.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "game/CTitleTask.h"
#include "game/GameSaveData.h"
#include "libtp/hid/Pad.h"

static constexpr int32_t kDecimal = 10; // for strtol and its like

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

/** @brief The last ending a save has seen: each has its music, and the last two have a 3D scene behind the menu. */
static constexpr NamedValue<uint32_t> kEndings[] = {
    { "a", kEndingA_maybe }, { "b", kEndingB_maybe }, { "c", kEndingC_maybe }, { "d", kEndingD }, { "e", kEndingE },
};

static constexpr const char* kNoSave = "none";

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
    { "left", tp::hid::KeyCode::Left },
    { "right", tp::hid::KeyCode::Right },
    { "enter", tp::hid::KeyCode::Enter },
    { "escape", tp::hid::KeyCode::Escape },
    { "space", tp::hid::KeyCode::Space },
    { "f9", static_cast<tp::hid::KeyCode>(static_cast<uint32_t>(tp::hid::KeyCode::F1) + 8) },
    { "pageup", tp::hid::KeyCode::PageUp },
    { "pagedown", tp::hid::KeyCode::PageDown },
    { "end", tp::hid::KeyCode::End },
};

/** @brief "a" to "z" and "0" to "9". */
static bool ParseLetter(const std::string& Text, tp::hid::KeyCode& Result)
{
    if (Text.size() != 1 || !((Text[0] >= 'a' && Text[0] <= 'z') || (Text[0] >= '0' && Text[0] <= '9')))
    {
        return false;
    }

    const auto Digit = static_cast<tp::hid::KeyCode>(static_cast<int32_t>(tp::hid::KeyCode::Digit0) + Text[0] - '0');
    Result = Text[0] >= 'a' ? tp::hid::GetLetterKey(Text[0]) : Digit;

    return true;
}

/** @brief And what the mouse can do. */
static constexpr NamedValue<KeyPress::MouseMove> kMouseNames[] = {
    { "lookright", { 10, 0, 0 } },
    { "lookdown", { 0, 10, 0 } },
    { "wheel", { 0, 0, 30 } }, // a quarter of a turn
    { "middle", { 0, 0, 0, tp::hid::MOUSE_MIDDLE } },
};

/** @brief The buttons of a pad. The first does nothing in a menu: from then on a pad is what the player has used last. */
static constexpr NamedValue<uint32_t> kPadNames[] = {
    { "pad", tp::hid::PAD_LEFT_THUMB },           { "pad_up", tp::hid::PAD_UP },
    { "pad_down", tp::hid::PAD_DOWN },            { "pad_left", tp::hid::PAD_LEFT },
    { "pad_right", tp::hid::PAD_RIGHT },          { "pad_a", tp::hid::PAD_A },
    { "pad_b", tp::hid::PAD_B },                  { "pad_x", tp::hid::PAD_X },
    { "pad_y", tp::hid::PAD_Y },                  { "pad_start", tp::hid::PAD_START },
    { "pad_back", tp::hid::PAD_BACK },            { "pad_lb", tp::hid::PAD_LEFT_SHOULDER },
    { "pad_rb", tp::hid::PAD_RIGHT_SHOULDER },    { "pad_lt", tp::hid::PAD_LEFT_TRIGGER },
    { "pad_rt", tp::hid::PAD_RIGHT_TRIGGER },
};

/** @brief "point_960_540" puts the pointer there, in points of a picture of 1920 x 1080; "click_960_540" also presses the left button. */
static bool ParsePoint(const std::string& Text, KeyPress::MouseMove& Result)
{
    static constexpr float kPictureWidth = 1920.0f;
    static constexpr float kPictureHeight = 1080.0f;

    int32_t X = 0;
    int32_t Y = 0;
    const bool IsClick = sscanf_s(Text.c_str(), "click_%d_%d", &X, &Y) == 2;

    if (!IsClick && sscanf_s(Text.c_str(), "point_%d_%d", &X, &Y) != 2)
    {
        return false;
    }

    Result = { 1, 0, 0, static_cast<uint8_t>(IsClick ? tp::hid::MOUSE_LEFT : 0), static_cast<float>(X) / kPictureWidth,
               static_cast<float>(Y) / kPictureHeight };

    return true;
}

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
    for (size_t Start = 0; Start < Text.size();)
    {
        const size_t End = std::min(Text.find(',', Start), Text.size());
        const size_t Colon = Text.find(':', Start);
        KeyPress Press = {};

        std::string Key = Colon < End ? Text.substr(Colon + 1, End - Colon - 1) : "";

        if (const size_t Times = Key.find('*'); Times != std::string::npos)
        {
            Press.m_HeldFrames = static_cast<uint32_t>(strtoul(Key.c_str() + Times + 1, nullptr, kDecimal));
            Key.resize(Times);
        }

        if (!ParseName(kPadNames, Key, Press.m_PadButtons) && !ParseName(kKeyNames, Key, Press.m_Key) && !ParseLetter(Key, Press.m_Key) &&
            !ParseName(kMouseNames, Key, Press.m_Mouse) && !ParsePoint(Key, Press.m_Mouse))
        {
            return false;
        }

        Press.m_Frame = strtoull(Text.c_str() + Start, nullptr, kDecimal);
        Result.push_back(Press);
        Start = End + 1;
    }

    return !Result.empty();
}

/** @brief "a_mount_field_01,a_desert_field_02". */
static std::vector<std::string> SplitNames(const std::string& Text)
{
    std::vector<std::string> Names;

    for (size_t Start = 0; Start < Text.size();)
    {
        const size_t End = std::min(Text.find(',', Start), Text.size());
        Names.push_back(Text.substr(Start, End - Start));
        Start = End + 1;
    }

    return Names;
}

/** @brief "35", "efC_guard01" or "6403,A_MOUNT_ROBOT": a number or a name, and the PACK it is in. */
static void ParseEffect(const std::string& Value, ModelChoice& Model)
{
    const size_t End = std::min(Value.find(','), Value.size());
    Model.m_Effect = Value.substr(0, End);
    Model.m_EffectPack = Value.substr(std::min(End + 1, Value.size()));
}

/** @brief The name of a scene, and the number of the cut where it begins, from 1 on. */
static void ParseScene(const std::string& Value, ModelChoice& Model)
{
    const size_t Comma = Value.find(',');
    Model.m_Scene = Value.substr(0, Comma);

    if (Comma != std::string::npos)
    {
        Model.m_SceneCut = strtol(Value.c_str() + Comma + 1, nullptr, kDecimal) - 1;
    }
}

/** @brief "5:3,1002": three of number 5, and one of number 1002. */
static bool ParseThings(const char* Value, std::vector<std::pair<int32_t, int32_t>>& Things)
{
    while (*Value != '\0')
    {
        char* pRest = nullptr;
        const int32_t Number = strtol(Value, &pRest, kDecimal);
        int32_t Count = 1;

        if (pRest == Value)
        {
            return false;
        }

        if (*pRest == ':')
        {
            Count = strtol(pRest + 1, &pRest, kDecimal);
        }

        Things.emplace_back(Number, Count);

        if (*pRest != '\0' && *pRest != ',')
        {
            return false;
        }

        Value = *pRest == ',' ? pRest + 1 : pRest;
    }

    return true;
}

/** @brief Three numbers for a place, and if there are more, the degrees to the left and up. */
static bool ParsePoint(const char* Value, ViewPoint& Point)
{
    static constexpr int kPlaceOnly = 3;

    return sscanf_s(Value, "%f,%f,%f,%f,%f", &Point.m_Position.m_X, &Point.m_Position.m_Y, &Point.m_Position.m_Z, &Point.m_Yaw,
                    &Point.m_Pitch) >= kPlaceOnly;
}

/** @brief A place without its height, "x,z" or "x,,z,left,up": the character then stands on the floor there. */
static bool ParsePlace(const char* Value, ModelChoice& Model)
{
    static constexpr int kSides = 2;

    ViewPoint& Point = Model.m_Place;
    int Read = 0;
    Model.m_bMovesPlayer = true; // with --scripts
    Model.m_bIsOnFloor =
        sscanf_s(Value, "%f,,%f,%f,%f", &Point.m_Position.m_X, &Point.m_Position.m_Z, &Point.m_Yaw, &Point.m_Pitch) >= kSides;

    if (!Model.m_bIsOnFloor && sscanf_s(Value, "%f,%f%n", &Point.m_Position.m_X, &Point.m_Position.m_Z, &Read) == kSides)
    {
        Model.m_bIsOnFloor = Value[Read] == '\0';
    }

    return Model.m_bIsOnFloor || ParsePoint(Value, Point);
}

/** @brief The buttons for fighting that are down in a step: ",light", ",heavy", ",slot1" to ",slot4", ",lock", as many as there are. */
static const char* ParseFightButtons(const char* Value, uint8_t& Held)
{
    static constexpr const char* kNames[] = { ",light", ",heavy", ",slot1", ",slot2", ",slot3", ",slot4", ",lock" };

    for (size_t Index = 0; Index < std::size(kNames); ++Index)
    {
        if (strncmp(Value, kNames[Index], strlen(kNames[Index])) == 0)
        {
            Held |= static_cast<uint8_t>(1u << Index);

            return ParseFightButtons(Value + strlen(kNames[Index]), Held);
        }
    }

    return Value;
}

/**
 * @brief Steps with a "_" between them, each "seconds:right,ahead", then how the camera is turned if it is, then ",jump" or ",use", then the
 * buttons for fighting.
 */
static bool ParseHands(const char* Value, std::vector<HandStep>& Steps)
{
    static constexpr int kStickValues = 3;
    static constexpr int kLookValues = 2;
    static constexpr const char* kJump = ",jump";
    static constexpr const char* kUse = ",use";
    static constexpr const char* kLife = ",life=";
    static constexpr const char* kSwitch = ",switch";
    static constexpr const char* kHunt = ",hunt";
    static constexpr const char* kFollow = ",follow";
    static constexpr int kPlaceValues = 2;

    while (*Value != '\0')
    {
        HandStep Step;
        int Read = 0;

        if (sscanf_s(Value, "%f:%f,%f%n", &Step.m_Seconds, &Step.m_Input.m_Move.m_X, &Step.m_Input.m_Move.m_Y, &Read) != kStickValues)
        {
            return false;
        }

        Value += Read;
        Read = 0;

        if (sscanf_s(Value, ",%f,%f%n", &Step.m_Input.m_Look.m_X, &Step.m_Input.m_Look.m_Y, &Read) == kLookValues)
        {
            Value += Read;
        }

        Step.m_Input.m_bJumpPressed = strncmp(Value, kJump, strlen(kJump)) == 0;
        Step.m_Input.m_bJumpHeld = Step.m_Input.m_bJumpPressed; // until the next step
        Value += Step.m_Input.m_bJumpPressed ? strlen(kJump) : 0;
        Step.m_Input.m_bUsePressed = strncmp(Value, kUse, strlen(kUse)) == 0;
        Step.m_Input.m_bUseHeld = Step.m_Input.m_bUsePressed; // until the next step
        Value += Step.m_Input.m_bUsePressed ? strlen(kUse) : 0;
        Step.m_Input.m_bSwitchPressed = strncmp(Value, kSwitch, strlen(kSwitch)) == 0;
        Value += Step.m_Input.m_bSwitchPressed ? strlen(kSwitch) : 0;

        if (strncmp(Value, kLife, strlen(kLife)) == 0)
        {
            char* pRest = nullptr;
            Step.m_Life = static_cast<int32_t>(strtol(Value + strlen(kLife), &pRest, kDecimal));
            Value = pRest;
        }

        Value = ParseFightButtons(Value, Step.m_Input.m_FightHeld);

        if (strncmp(Value, kHunt, strlen(kHunt)) == 0)
        {
            Step.m_bHunts = true;
            Value += strlen(kHunt);
            tp::K_MATH::CVector After;
            Read = 0;

            if (sscanf_s(Value, ":%f,%f%n", &After.m_X, &After.m_Z, &Read) == kPlaceValues)
            {
                Step.m_AfterHunt = After;
                Value += Read;
            }
        }

        Step.m_bFollows = strncmp(Value, kFollow, strlen(kFollow)) == 0;
        Value += Step.m_bFollows ? strlen(kFollow) : 0;
        Steps.push_back(Step);

        if (*Value != '\0' && *Value++ != '_')
        {
            return false;
        }
    }

    return true;
}

const char* Options::GetUsage(void) noexcept
{
    return "capgras [--game <game folder>] [--start logos|title|menu] [--language jp|en|fr|de|it|es|cs|ct|kr]\n"
           "        [--ending a|b|c|d|e] [--save <file>|none] [--save-folder <folder>]\n"
           "capgras [--game <game folder>] --textures | --texture <PACK> [--first <texture>]\n"
           "capgras [--game <game folder>] --map <name>,...\n"
           "capgras [--game <game folder>] --view <name> [--camera <x>,<y>,<z>,<left>,<up>] [--show 0 to 8] [--ev <exposure>]\n"
           "        [--stage <number>] [--entrance <number>] [--player <name>] [--detail 1|0.8|0.5|full] [--scripts]\n"
           "        [--effect <number or name>[,<PACK>] --place <x>,[<y>],<z>] [--scene <name>[,<cut>]]\n"
           "        [--auto-dash] [--strike-all]\n"
           "capgras [--game <game folder>] --scenes [<name>[,<cut>]]\n"
           "capgras [--game <game folder>] --model <PACK> [--motion <name or number>] [--place <x>,[<y>],<z>[,<left>,<up>]]\n"
           "The first shows the title screen, the second textures: those the boot has loaded, or a PACK's. There the arrows\n"
           "choose one, Enter shows it alone or all of them, Escape closes the window.\n"
           "The third loads maps, one after the other, says what is in them and ends. The fourth draws one: W, A, S, D and\n"
           "the arrows or a pad fly through it, Shift is faster, 1 to 6 show the parts of the G-buffer, 7 what the map's\n"
           "lamps and the sun light, 8 (at first) that as the game shows it, 0 a lamp of ours. Sky, sun, shadows and exposure are those\n"
           "of the map's stage, unless --stage names another or --ev says how bright. --detail is the game's own option: how\n"
           "large a mesh has to be on the screen for its finer levels of detail; full has nothing but the finest. The fifth draws\n"
           "a character (snow/chara/nier010), which stands in the map if there is a --view as well, on its floor when --place\n"
           "leaves the height out; the space bar takes its next motion. --entrance brings the player into the map, at that\n"
           "point of the map's script (1 is where most are entered): nierB, or the --player nierT, nierY, nierF or kaineE.\n"
           "--weapon <number>[,drawn] gives the player another weapon than the save's, 0 to 50, at first in the hand if wanted;\n"
           "--book the book that flies along, --kaine lets her go along. --learned gives all magic and words, and the pages about playing.\n"
           "--magic <number>,... puts magic on the buttons slot1 to slot4: 3 the dark blast, 6 the dark lance, 1 to guard, 2 to evade.\n"
           "Then the game's camera follows, and it is played: W, A, S, D or the left stick walk, Alt slowly, the space bar or A\n"
           "jumps, twice, the mouse, the arrows or the right stick turn the camera. With --camera the view stays.\n"
           "With --auto-dash whoever runs for three seconds dashes: an option of the game's settings, off in a new save.\n"
           "With --strike-all the player also strikes people, dogs, pigs and cats, which the game does not let them do. All of them\n"
           "bleed and die then.\n"
           "With --scripts the map's own script brings the map and runs in it, as far as its commands are built. It also brings\n"
           "the next one, through a way out or with F or B at a door. --place says where the player goes when it is ready.\n"
           "--effect starts one of the game's effects at --place, by the number or the name that it has, whenever it is over;\n"
           "without a PACK (A_MOUNT_ROBOT) it is one of those that characters share. decal7 is blood on the ground, 0 to 15.\n"
           "--scene plays a scene of the story in the map, from its beginning with its sound, or from a cut on without it.\n"
           "--scenes lists all scenes of the story and what each still lacks; the chosen one is played in its map. Meanwhile the\n"
           "space bar holds it, Left and Right go 5 seconds back and on, Up and Down by a cut, R begins again, T turns the texts\n"
           "off, H hides the line with the keys, and Escape goes back to the list. F lets the camera fly from where it is: with\n"
           "W, A, S, D, Q and E for down and up, the mouse and Shift; the wheel zooms, C levels it, F gives it back.\n"
           "--ending shows the title of a save that has seen it: music, and after D and E a scene behind the menu.\n"
           "--save reads another save file than the last one, or none. The game saves into a folder of this program's own\n"
           "(CapgrasDelusion\\save in the player's local data) or into --save-folder, never into the game's; with --save none\n"
           "it saves only if there is a --save-folder.\n"
           "The game opens its menu by itself when another window becomes the active one; not with --no-focus-pause.\n"
           "For tests: [--hidden] [--no-focus] [--no-sound | --sound-file <out.wav>] [--frames <count>]\n"
           "           [--capture <out.bmp>] [--capture-frame <number>,...] [--d3d-debug] [--resolution <0.1 to 1>]\n"
           "           [--no-scenes]: those of the story are over as soon as a script starts them\n"
           "           [--radio <number>] [--talk <number>[,<kind of window>]] [--info <number>[,<number for a tag>]...]\n"
           "           [--caption <number>], as soon as a map with --view is there\n"
           "           [--chapter <number>[,<number of one that is done before it>]...]: the game begins there, without the title\n"
           "           [--flags <number>,...]: flags of the story that are on before a map with --scripts begins\n"
           "           [--things <number>[:<count>],...], what the player has in a map with --view; from 1000 on they are weapons\n"
           "           [--level <number>]: of the player in a map with --view, 1 to 99\n"
           "           [--gpu-times <out.csv>: how long the GPU works on each pass, over the last half of --frames]\n"
           "           [--check-bindings <out.csv>]: what the shaders of each pass ask for and do not get, over --frames\n"
           "           [--frame-times <milliseconds>,...], what each frame counts in turn, and not the clock; 33.3 at most\n"
           "           [--capture-scene <seconds of a scene>,...]: a picture at each, numbered from 1, and then it ends\n"
           "           [--scenes all[,<seconds>[,<name of the first>]]]: every scene in turn, to its end, or for so long and\n"
           "                    then its last cut, one in the middle and the first; with\n"
           "                    --capture a picture of each from its middle, with its name\n"
           "           [--call <function of the map's script>[,<seconds>]], as soon as that runs, or later\n"
           "           [--enemies <number>,...]: groups of enemies out of the map's table, at the same time, and how\n"
           "                    far away they are, every two seconds\n"
           "           [--people]: the log says every ten seconds how the people of the map get on\n"
           "           [--hands <seconds>:<right>,<ahead>[,<look right>,<look up>][,jump|,use|,switch][,life=<number>][,light][,heavy]\n"
           "                    [,slot1 to ,slot4][,lock][,hunt[:<x>,<z>]: goes to the nearest enemy and strikes, or holds the\n"
           "                    buttons before it, and to a place when there is none][,follow: goes where the story's mark on the map\n"
           "                    is, uses what is offered there, and fights whoever is near on the way]_...]\n"
           "           [--way <x>,<z>[,use][,fight]_...]: the player walks from place to place by the map's own ways, in the next map,\n"
           "                    too, and uses what is there; with --capture a picture at each. It ends a little after the last\n"
           "           [--keys <frame>:up|down|left|right|pageup|pagedown|end|enter|escape|space|f9|<letter or digit>|\n"
           "                    lookright|lookdown|wheel|middle|click_<x>_<y>|point_<x>_<y>|pad|pad_up|pad_down|pad_left|\n"
           "                    pad_right|pad_a|pad_b|pad_x|pad_y|pad_lb|pad_rb|pad_lt|pad_rt|pad_start|pad_back,...]\n"
           "           [--type <the player's name>]\n"
           "           [--give-up <times>], with --keys: so many times the player leaves by \"Exit\" after losing\n"
           "A key with *80 behind it is held for 80 frames.\n"
           "Keys come one after the other, none before its frame, and wait until a menu listens. With --view the frames\n"
           "count from when the map can be seen.";
}

/** @brief Places with a "_" between them, each "x,z", then ",use" or ",fight". */
static bool ParseWay(const char* Value, std::vector<WayPlace>& Places)
{
    static constexpr int kPlaceValues = 2;
    static constexpr const char* kUse = ",use";
    static constexpr const char* kFight = ",fight";

    while (*Value != '\0')
    {
        WayPlace Place;
        int Read = 0;

        if (sscanf_s(Value, "%f,%f%n", &Place.m_Place.m_X, &Place.m_Place.m_Z, &Read) != kPlaceValues)
        {
            return false;
        }

        Value += Read;
        Place.m_bUses = strncmp(Value, kUse, strlen(kUse)) == 0;
        Value += Place.m_bUses ? strlen(kUse) : 0;
        Place.m_bFights = strncmp(Value, kFight, strlen(kFight)) == 0;
        Value += Place.m_bFights ? strlen(kFight) : 0;
        Places.push_back(Place);

        if (*Value != '\0' && *Value++ != '_')
        {
            return false;
        }
    }

    return true;
}

/** @brief "all[,<seconds>[,<the first>]]" for a test, or "<name>[,<cut>]". */
void Options::ParseSceneList(const std::string& Value)
{
    const size_t Comma = std::min(Value.find(','), Value.size());
    const std::string Name = Value.substr(0, Comma);
    const std::string Rest = Value.substr(std::min(Comma + 1, Value.size()));

    if (Name != "all")
    {
        m_FirstScene = Name;
        m_FirstSceneCut = Rest.empty() ? 0 : strtol(Rest.c_str(), nullptr, kDecimal) - 1;
        return;
    }

    const size_t Second = Rest.find(',');
    m_SceneTest = { strtof(Rest.c_str(), nullptr), Second != std::string::npos ? Rest.substr(Second + 1) : "" };
}

bool Options::Parse(int32_t Count, char** Arguments)
{
    for (int32_t Index = 1; Index < Count; ++Index)
    {
        const std::string Name = Arguments[Index];

        // The only one whose value can be left out.
        if (Name == "--scenes")
        {
            m_bShowsSceneList = true;

            if (Index + 1 < Count && strncmp(Arguments[Index + 1], "--", 2) != 0)
            {
                ParseSceneList(Arguments[++Index]);
            }

            continue;
        }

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
    else if (Name == "--hidden")
    {
        m_bIsHidden = true;
    }
    else if (Name == "--no-sound")
    {
        m_bHasSound = false;
    }
    else if (Name == "--no-scenes")
    {
        m_bHasScenes = false;
    }
    else if (Name == "--no-focus-pause")
    {
        m_bPausesWithoutFocus = false;
    }
    else if (Name == "--scripts")
    {
        m_Model.m_bRunsScript = true;
    }
    else if (Name == "--people")
    {
        m_Model.m_bWatchesPeople = true;
    }
    else if (Name == "--book")
    {
        m_Model.m_bHasBook = true;
    }
    else if (Name == "--learned")
    {
        m_Model.m_bKnowsAll = true;
    }
    else if (Name == "--kaine")
    {
        m_Model.m_bHasKaine = true;
    }
    else if (Name == "--auto-dash")
    {
        m_Model.m_bDashesByItself = true;
    }
    else if (Name == "--strike-all")
    {
        m_Model.m_bStrikesAll = true;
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

/** @brief Whole numbers with commas between them. */
static bool ParseNumbers(const char* Value, std::vector<int32_t>& Numbers)
{
    while (true)
    {
        char* pRest = nullptr;
        Numbers.push_back(static_cast<int32_t>(strtol(Value, &pRest, kDecimal)));

        if (pRest == Value || (*pRest != ',' && *pRest != '\0'))
        {
            return false;
        }

        if (*pRest == '\0')
        {
            return true;
        }

        Value = pRest + 1;
    }
}

std::optional<std::pair<const Chapter*, StoryTasks>> Options::FindChapter(void) const noexcept
{
    const std::span<const Chapter> All = Chapters::GetAll();
    const auto IsThere = [&All](int32_t Number) { return Number >= 1 && static_cast<size_t>(Number) <= All.size(); };

    if (m_Chapter.empty() || !std::ranges::all_of(m_Chapter, IsThere))
    {
        return std::nullopt;
    }

    const Chapter& First = All[static_cast<size_t>(m_Chapter.front()) - 1];
    StoryTasks Done = m_Chapter.size() > 1 ? StoryTask_None : Chapters::GetFewest(First);

    for (size_t Index = 1; Index < m_Chapter.size(); ++Index)
    {
        Done |= All[static_cast<size_t>(m_Chapter[Index]) - 1].m_Task;
    }

    return Chapters::Fits(First, Done) ? std::optional(std::pair(&First, Done)) : std::nullopt;
}

bool Options::ParseValue(const std::string& Name, const char* Value)
{
    if (Name == "--start")
    {
        return ParseName(kStartModes, Value, m_StartMode);
    }

    if (Name == "--language")
    {
        return ParseName(kLanguages, Value, m_Language.emplace());
    }

    if (Name == "--ending")
    {
        return ParseName(kEndings, Value, m_Endings);
    }

    if (Name == "--keys")
    {
        return ParseKeys(Value, m_Keys);
    }

    if (Name == "--give-up")
    {
        m_GiveUps = static_cast<int32_t>(strtol(Value, nullptr, kDecimal));

        return m_GiveUps > 0;
    }

    if (Name == "--type")
    {
        m_TypedText = Value;
        return true;
    }

    if (Name == "--save")
    {
        m_bUsesSave = strcmp(Value, kNoSave) != 0;
        m_SavePath = m_bUsesSave ? Value : "";
    }
    else if (Name == "--save-folder")
    {
        m_SaveFolder = Value;
    }
    else if (Name == "--game")
    {
        m_GameFolder = std::string(Value) + "/";
    }
    else if (Name == "--sound-file")
    {
        m_SoundFile = Value;
    }
    else if (Name == "--texture")
    {
        m_PackName = Value;
        m_bShowsTextures = true;
    }
    else if (Name == "--map")
    {
        m_MapNames = SplitNames(Value);
        return !m_MapNames.empty();
    }
    else if (Name == "--view")
    {
        m_ViewedMap = Value;
    }
    else if (Name == "--camera")
    {
        return ParsePoint(Value, m_ViewPoint.emplace());
    }
    else if (Name == "--model")
    {
        m_Model.m_PackName = Value;
    }
    else if (Name == "--motion")
    {
        m_Model.m_Motion = Value;
    }
    else if (Name == "--player")
    {
        m_Model.m_Player = Value;
    }
    else if (Name == "--weapon")
    {
        char* pEnd = nullptr;
        m_Model.m_Weapon = strtol(Value, &pEnd, kDecimal);
        m_Model.m_bDrawsWeapon = strcmp(pEnd, ",drawn") == 0;

        return pEnd != Value && (*pEnd == '\0' || m_Model.m_bDrawsWeapon) && *m_Model.m_Weapon >= 0 &&
               *m_Model.m_Weapon < static_cast<int32_t>(GameSaveData::kWeaponCount);
    }
    else if (Name == "--entrance")
    {
        m_Model.m_Entrance = strtol(Value, nullptr, kDecimal);
    }
    else if (Name == "--call")
    {
        const char* const pSeconds = strchr(Value, ',');
        m_Model.m_Call = pSeconds != nullptr ? std::string(Value, pSeconds) : std::string(Value);
        m_Model.m_SecondsToCall = pSeconds != nullptr ? strtof(pSeconds + 1, nullptr) : 0.0f;
    }
    else if (Name == "--hands")
    {
        return ParseHands(Value, m_Model.m_Hands);
    }
    else if (Name == "--way")
    {
        return ParseWay(Value, m_Model.m_Way);
    }
    else if (Name == "--place")
    {
        return ParsePlace(Value, m_Model);
    }
    else if (Name == "--effect")
    {
        ParseEffect(Value, m_Model);
    }
    else if (Name == "--scene")
    {
        ParseScene(Value, m_Model);
    }
    else if (Name == "--show")
    {
        m_ShownPicture = strtoul(Value, nullptr, kDecimal);
    }
    else if (Name == "--ev")
    {
        m_Ev = strtof(Value, nullptr);
    }
    else if (Name == "--stage")
    {
        m_Stage = static_cast<StageId>(strtoul(Value, nullptr, kDecimal));
    }
    else if (Name == "--radio")
    {
        m_Radio = static_cast<int32_t>(strtol(Value, nullptr, kDecimal));
    }
    else if (Name == "--talk")
    {
        char* pRest = nullptr;
        m_Talk = static_cast<int32_t>(strtol(Value, &pRest, kDecimal));
        m_TalkKind = *pRest == ',' ? static_cast<int32_t>(strtol(pRest + 1, nullptr, kDecimal)) : 0;
    }
    else if (Name == "--caption")
    {
        m_Caption = static_cast<int32_t>(strtol(Value, nullptr, kDecimal));
    }
    else if (Name == "--info")
    {
        return ParseNumbers(Value, m_Info);
    }
    else if (Name == "--enemies")
    {
        return ParseNumbers(Value, m_Model.m_EnemyGroups);
    }
    else if (Name == "--magic")
    {
        m_Model.m_bHasBook = true;

        return ParseNumbers(Value, m_Model.m_Magics) && m_Model.m_Magics.size() <= GameSaveData::kMagicSlotCount;
    }
    else if (Name == "--flags")
    {
        return ParseNumbers(Value, m_Flags);
    }
    else if (Name == "--chapter")
    {
        return ParseNumbers(Value, m_Chapter) && FindChapter().has_value();
    }
    else if (Name == "--money")
    {
        m_Money = static_cast<int32_t>(strtol(Value, nullptr, kDecimal));

        return m_Money >= 0;
    }
    else if (Name == "--level")
    {
        static constexpr int32_t kHighest = 99;
        m_Level = static_cast<int32_t>(strtol(Value, nullptr, kDecimal));

        return m_Level > 0 && m_Level <= kHighest;
    }
    else if (Name == "--things")
    {
        return ParseThings(Value, m_Things);
    }
    else if (Name == "--resolution")
    {
        m_ResolutionScale = strtof(Value, nullptr);
    }
    else if (Name == "--detail")
    {
        m_bChoosesDetail = true;
        m_Detail.m_bEnabled = strcmp(Value, "full") != 0;
        m_Detail.m_Scale = m_Detail.m_bEnabled ? strtof(Value, nullptr) : 1.0f;

        return m_Detail.m_Scale > 0.0f;
    }
    else if (Name == "--first")
    {
        m_TextureName = Value;
    }
    else if (Name == "--frames")
    {
        m_FrameCount = strtoull(Value, nullptr, kDecimal);
    }
    else if (Name == "--frame-times")
    {
        static constexpr float kMillisecondsPerSecond = 1000.0f;

        for (const std::string& Milliseconds : SplitNames(Value))
        {
            m_FrameTimes.push_back(strtof(Milliseconds.c_str(), nullptr) / kMillisecondsPerSecond);
        }

        return !m_FrameTimes.empty();
    }
    else if (Name == "--capture-scene")
    {
        for (const std::string& Seconds : SplitNames(Value))
        {
            m_CaptureSceneTimes.push_back(strtof(Seconds.c_str(), nullptr));
        }

        return !m_CaptureSceneTimes.empty();
    }
    else if (Name == "--capture")
    {
        m_CapturePath = Value;
    }
    else if (Name == "--gpu-times")
    {
        m_GpuTimesPath = Value;
    }
    else if (Name == "--check-bindings")
    {
        m_BindingsPath = Value;
    }
    else if (Name == "--capture-frame")
    {
        m_CaptureFrames.clear();

        for (const std::string& Number : SplitNames(Value))
        {
            m_CaptureFrames.push_back(strtoull(Number.c_str(), nullptr, kDecimal));
        }

        return !m_CaptureFrames.empty();
    }
    else
    {
        return false;
    }

    return true;
}
