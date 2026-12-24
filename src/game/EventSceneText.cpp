#include "game/EventSceneText.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <string_view>


using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr const char* kSeparators = " \t=,();\r\n\""; // 0x140B84CB8
static constexpr float kSecondsPerFrame = 1.0f / 60.0f;      // 0x140ABDC14

EventSceneLine::EventSceneLine(const std::string& Line)
{
    size_t First = Line.find_first_not_of(kSeparators);

    while (First != std::string::npos)
    {
        const size_t End = Line.find_first_of(kSeparators, First);
        m_Words.push_back(Line.substr(First, End - First));
        First = Line.find_first_not_of(kSeparators, End);
    }
}

float EventSceneLine::GetFloat(size_t Index, float Default) const noexcept
{
    const char* const pText = GetText(Index);
    char* pEnd = nullptr;
    const double Value = strtod(pText, &pEnd);

    return pEnd != pText ? static_cast<float>(Value) : Default;
}

int32_t EventSceneLine::GetInt(size_t Index, int32_t Default) const noexcept
{
    static constexpr int kDecimal = 10;
    static constexpr int kByPrefix = 0;

    const std::string_view Text = GetText(Index);
    char* pEnd = nullptr;
    const long Value = strtol(Text.data(), &pEnd, Text.starts_with("0x") || Text.starts_with("0X") ? kByPrefix : kDecimal);

    return pEnd != Text.data() ? static_cast<int32_t>(Value) : Default;
}

float EventSceneLine::GetSeconds(size_t Index) const noexcept
{
    return static_cast<float>(GetInt(Index)) * kSecondsPerFrame;
}

CMatrix EventPlace::GetMatrix(void) const noexcept
{
    return tp::K_MATH::MakeTransform(m_Offset, tp::K_MATH::MakeRotation(m_Angles), 1.0f);
}

static CVector GetVector(const EventSceneLine& Line)
{
    return { Line.GetFloat(0), Line.GetFloat(1), Line.GetFloat(2) };
}

/** @brief The text of a file, line by line, without those that say nothing. */
static std::vector<EventSceneLine> SplitLines(std::span<const uint8_t> File)
{
    static constexpr size_t kLongestLine = 511;

    const std::string_view Text(reinterpret_cast<const char*>(File.data()), File.size());
    std::vector<EventSceneLine> Lines;

    for (size_t First = 0; First < Text.size();)
    {
        const size_t End = std::min(Text.find('\n', First), Text.size());
        const std::string_view Line = Text.substr(First, std::min(End - First, kLongestLine));
        First = End + 1;

        if (Line.empty() || Line.front() == '/' || Line.front() == '\r')
        {
            continue;
        }

        if (EventSceneLine Words{ std::string(Line) }; !Words.IsEmpty())
        {
            Lines.push_back(std::move(Words));
        }
    }

    return Lines;
}

/** @brief The case 23 of 0x140378370 (read). The third number is the frame at which it ends. */
static EventCamera ReadCamera(const EventSceneLine& Line)
{
    // One line has the other mark, and so has the name of the PACK, where all of them do.
    static constexpr std::string_view kEndings[] = { ".emt", "_emt" };
    static constexpr size_t kPlace = 3;

    EventCamera Camera;
    Camera.m_File = Line.GetText(0);

    for (const std::string_view Ending : kEndings)
    {
        if (Camera.m_File.ends_with(Ending))
        {
            Camera.m_File.resize(Camera.m_File.size() - Ending.size());
        }
    }

    const int32_t First = Line.GetInt(1);
    Camera.m_Start = static_cast<float>(First) * kSecondsPerFrame;
    Camera.m_Length = static_cast<float>(Line.GetInt(2) - First) * kSecondsPerFrame;

    if (Line.GetCount() > kPlace)
    {
        const auto Get = [&Line](size_t Index) { return Line.GetFloat(kPlace + Index); };
        Camera.m_Place.m_Offset = { Get(0), Get(1), Get(2) };
        Camera.m_Place.m_Angles = { Get(3), Get(4), Get(5) };
    }

    return Camera;
}

uint32_t GetEventAreaNumber(int32_t Number) noexcept
{
    static constexpr int32_t kEventNumbers = 64;

    if (Number < -kEventNumbers || Number > kEventNumbers)
    {
        return 0;
    }

    return static_cast<uint32_t>(Number < 0 ? -Number : Number + kEventNumbers);
}

/** @brief The case 24 of 0x140378370 (read). */
static EventAreaChange ReadArea(const EventSceneLine& Line)
{
    static constexpr size_t kWind = 4; // behind a switch of which nothing else is known
    static constexpr size_t kCountWithWind = 5;

    EventAreaChange Change;
    Change.m_Number = GetEventAreaNumber(Line.GetInt(0));
    Change.m_Start = Line.GetSeconds(1);
    Change.m_Seconds = Line.GetSeconds(2);

    const bool HasOwnWind = Line.GetCount() >= kCountWithWind && Line.GetInt(kWind - 1) == 0;
    Change.m_WindNumber = HasOwnWind ? static_cast<uint32_t>(Line.GetInt(kWind)) : Change.m_Number;

    return Change;
}

static std::string MakeLower(std::string Text)
{
    std::transform(Text.begin(), Text.end(), Text.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Text;
}

/** @brief The case 46 of 0x140378370 with its part of 0x140380470 (read). */
static EventModel ReadModel(const EventSceneLine& Line, const std::vector<EventModel>& Others)
{
    static constexpr std::string_view kPathEnding = ".emt";
    static constexpr size_t kGroup = 3;

    EventModel Model;
    const std::string_view Path = Line.GetText(1);
    Model.m_Name = MakeLower(Line.GetKey());
    Model.m_Motion = Line.GetText(0);
    Model.m_PathFile = Path.find(kPathEnding) != std::string_view::npos ? Path : std::string_view();
    Model.m_PathStart = Line.GetSeconds(2);
    Model.m_Group = Line.GetInt(kGroup, -1);
    Model.m_Number = static_cast<int32_t>(std::ranges::count_if(
        Others, [&Model](const EventModel& Other) { return Other.m_Name == Model.m_Name && Other.m_Group == Model.m_Group; }));

    return Model;
}

/** @brief The cases 42 and 43 of 0x140378370 (read). */
static EventMotion ReadMotion(const EventSceneLine& Line, bool IsAdded)
{
    enum Word : size_t
    {
        Word_Model,
        Word_Number,
        Word_Motion,
        Word_Blend,
        Word_Loops,
        Word_Start,
        Word_Speed,
        Word_Frame,
        Word_Root,
    };

    EventMotion Motion;
    Motion.m_Model = MakeLower(Line.GetText(Word_Model));
    Motion.m_Number = Line.GetInt(Word_Number);
    Motion.m_Motion = Line.GetText(Word_Motion);
    Motion.m_bIsAdded = IsAdded;
    Motion.m_BlendSeconds = Line.GetSeconds(Word_Blend);
    Motion.m_bLoops = Line.GetInt(Word_Loops) != 0;
    Motion.m_Start = Line.GetSeconds(Word_Start);
    Motion.m_Speed = Line.GetFloat(Word_Speed, 1.0f);
    Motion.m_Frame = Line.GetFloat(Word_Frame);
    Motion.m_Root = static_cast<EventMotion::Root>(Line.GetInt(Word_Root));

    return Motion;
}

/** @brief The cases 35 and 36 of 0x140378370 (read): with a group of parts, all else stands one word further back. */
static EventShow ReadShow(const EventSceneLine& Line, bool IsForParts)
{
    static constexpr size_t kParts = 2;
    const size_t First = IsForParts ? kParts + 1 : kParts;

    EventShow Show;
    Show.m_Model = MakeLower(Line.GetText(0));
    Show.m_Number = Line.GetInt(1);
    Show.m_Parts = IsForParts ? Line.GetInt(kParts) : EventShow::kWhole;
    Show.m_bIsOn = Line.GetInt(First) != 0;
    Show.m_Frame = static_cast<float>(Line.GetInt(First + 1));

    return Show;
}

/** @brief Its fields are read where they are used, in 0x140397930; which word is which is inferred from their order. */
static EventSwitch ReadEffectSwitch(const EventSceneLine& Line)
{
    enum Word : size_t
    {
        Word_Number,
        Word_Index,
        Word_IsOn,
        Word_Frame,
    };

    return { EventSwitch::Kind::Effect, Line.GetInt(Word_Number), Line.GetInt(Word_Index), Line.GetInt(Word_IsOn) != 0,
             static_cast<float>(Line.GetInt(Word_Frame)) };
}

/** @brief The same. Two lines have seven words, of which the last two only say whether it is there. */
static EventBook ReadBook(const EventSceneLine& Line)
{
    enum Word : size_t
    {
        Word_Model,
        Word_Number,
        Word_Start,
        Word_Place,
        Word_WithEffect,
        Word_HasPresence,
        Word_Presence,
    };

    EventBook Book;
    Book.m_Model = MakeLower(Line.GetText(Word_Model));
    Book.m_Number = Line.GetInt(Word_Number);
    Book.m_Start = Line.GetSeconds(Word_Start);
    Book.m_Place = static_cast<EventBook::Place>(Line.GetInt(Word_Place));
    Book.m_bWithEffect = Line.GetInt(Word_WithEffect) != 0;

    if (Line.GetInt(Word_HasPresence) != 0)
    {
        Book.m_OnlyPresence = Line.GetInt(Word_Presence) != 0;
    }

    return Book;
}

/** @brief The case 45 of 0x140378370 (read), for an actor above it. Two more words are for the player in certain clothes only. */
static void ReadSwing(const EventSceneLine& Line, std::vector<EventModel>& Models)
{
    static constexpr size_t kSwings = 2;
    const std::string Name = MakeLower(Line.GetText(0));

    for (EventModel& Model : Models)
    {
        if (Model.m_Name == Name && Model.m_Number == Line.GetInt(1))
        {
            Model.m_bSwings = Line.GetInt(kSwings) != 0;
        }
    }
}

/**
 * @brief The cases 29 and 30 of 0x140378370 (read). The second word tells lines with one number apart, for DRAW_EFFECT. There are three
 * forms: on an animation, on an actor and at a point (measured in retail's 0x140380470).
 */
static EventEffect ReadEffect(const EventSceneLine& Line)
{
    static constexpr std::string_view kPathEnding = ".emt";

    enum Word : size_t
    {
        Word_Number = 0,
        Word_Index,
        Word_Where,

        Word_PathStart = 3,
        Word_PathEnd,
        Word_PathOffset,

        Word_ModelNumber = 3,
        Word_Part,

        Word_Start = 5, // of the two other forms
        Word_End,
    };

    EventEffect Effect;
    const std::string Where = Line.GetText(Word_Where);
    const bool IsOnPath = Where.find(kPathEnding) != std::string::npos;
    const bool IsAtPoint = Where.find_first_not_of("+-.0123456789") == std::string::npos;

    Effect.m_Number = Line.GetInt(Word_Number);
    Effect.m_Index = Line.GetInt(Word_Index);
    Effect.m_Start = Line.GetSeconds(IsOnPath ? Word_PathStart : Word_Start);
    Effect.m_End = Line.GetSeconds(IsOnPath ? Word_PathEnd : Word_End);

    if (IsOnPath)
    {
        Effect.m_PathFile = Where;
        Effect.m_PathOffset = Line.GetSeconds(Word_PathOffset);
    }
    else if (IsAtPoint)
    {
        Effect.m_Point = { Line.GetFloat(Word_Where), Line.GetFloat(Word_Where + 1), Line.GetFloat(Word_Where + 2) };
    }
    else
    {
        Effect.m_Model = MakeLower(Where);
        Effect.m_ModelNumber = Line.GetInt(Word_ModelNumber);
        Effect.m_Part = Line.GetInt(Word_Part);
    }

    return Effect;
}

/**
 * @brief The lines about blurs, for 0x140378370; nothing for another key. Their words are inferred from how many there are, from their size
 * and from the order in which 0x140397930 hands them on (read).
 */
static std::optional<EventBlur> ReadBlur(const std::string& Key, const EventSceneLine& Line)
{
    static constexpr size_t kWordsInWorld = 8; // a place in the world has a word more than one on the screen

    EventBlur Blur;
    size_t Word = 0;

    if (Key == "CAMERA_BLUR")
    {
        Blur.m_Kind = EventBlur::Kind::Camera;
        Blur.m_Strength = Line.GetFloat(Word++);
        Blur.m_Decay = Line.GetFloat(Word++);
    }
    else if (Key == "RADIAL_BLUR" || Key == "DIRECTION_BLUR")
    {
        const bool IsRadial = Key == "RADIAL_BLUR";
        Blur.m_Kind = IsRadial ? EventBlur::Kind::Radial : EventBlur::Kind::Direction;
        Blur.m_bIsOnScreen = IsRadial && Line.GetCount() < kWordsInWorld;

        if (IsRadial)
        {
            Blur.m_Place.m_X = Line.GetFloat(Word++);
            Blur.m_Place.m_Y = Line.GetFloat(Word++);
            Blur.m_Place.m_Z = Blur.m_bIsOnScreen ? 0.0f : Line.GetFloat(Word++);
        }
        else
        {
            Blur.m_Angle = Line.GetFloat(Word++);
        }

        Blur.m_Length = Line.GetFloat(Word++);
        Blur.m_Strength = Line.GetFloat(Word++);
        ++Word; // "blend" in the newer way to write it; nobody reads what becomes of it
    }
    else if (Key == "CROSS_FADE")
    {
        Blur.m_Kind = EventBlur::Kind::CrossFade;
    }
    else
    {
        return std::nullopt;
    }

    Blur.m_Start = Line.GetSeconds(Word);
    Blur.m_End = Line.GetSeconds(Word + 1);

    return Blur;
}

/** @brief Whether the program knows a line by this name: any other name is that of a model. In 0x140380470 (read). */
static bool IsKnownKey(std::string_view Key) noexcept
{
    static constexpr std::string_view kKeys[] = {
        "DRAW_EVENT_END", "CHARA_LIGHT_INDEX", "LIGHT", "GRID_LIGHT_INDEX",
    };

    return std::ranges::find(kKeys, Key) != std::end(kKeys);
}

/** @brief Reads line by line; what comes behind an actor, an effect or a camera moves it. */
class TextReader
{
public:
    void Read(const EventSceneLine& Line);

    EventSceneText m_Result;

private:
    void EndBlock(void);

    EventBlock m_Block;
    EventPlace* m_pPlace = nullptr; // 0x143782C98: whom OFFSET, ROTATE and SCALE are about
    bool m_bIsFirst = true;
    float m_Length = 0.0f; // of the cuts so far; retail adds them up in a float
};

/** @brief Opcode 4 (read): a cut without a camera does not count. */
void TextReader::EndBlock(void)
{
    if (m_bIsFirst)
    {
        m_Result.m_Scene = std::move(m_Block);
    }
    else if (!m_Block.m_Camera.m_File.empty())
    {
        m_Block.m_Beginning = m_Length;
        m_Length = static_cast<float>(m_Length + m_Block.m_Camera.m_Length);
        m_Result.m_Length = m_Length;
        m_Result.m_Cuts.push_back(std::move(m_Block));
    }

    m_Block = {};
    m_pPlace = nullptr;
    m_bIsFirst = false;
}

void TextReader::Read(const EventSceneLine& Line)
{
    static constexpr size_t kWordsOfModel = 3; // and the name of the model

    const std::string& Key = Line.GetKey();

    if (Key.front() == '$')
    {
        EndBlock();
    }
    else if (Key == "OFFSET" || Key == "ROTATE" || Key == "SCALE")
    {
        if (m_pPlace != nullptr)
        {
            (Key == "OFFSET" ? m_pPlace->m_Offset : Key == "ROTATE" ? m_pPlace->m_Angles : m_pPlace->m_Scale) = GetVector(Line);
        }
    }
    else if (Key == "CAMERA")
    {
        m_Block.m_Camera = ReadCamera(Line);
        m_pPlace = &m_Block.m_Camera.m_Place;
    }
    else if (Key == "AREA")
    {
        m_Block.m_Areas.push_back(ReadArea(Line));
    }
    else if (Key == "FADE_IN" || Key == "FADE_OUT")
    {
        m_Block.m_Fades.push_back({ Line.GetInt(0), Key == "FADE_IN", Line.GetSeconds(1), Line.GetSeconds(2) });
    }
    else if (const std::optional<EventBlur> Blur = ReadBlur(Key, Line))
    {
        m_Block.m_Blurs.push_back(*Blur);
    }
    else if (Key == "MOTION" || Key == "ADD_MOTION")
    {
        m_Block.m_Motions.push_back(ReadMotion(Line, Key != "MOTION"));
    }
    else if (Key == "DRAW" || Key == "DRAW_PARTS")
    {
        m_Block.m_Shows.push_back(ReadShow(Line, Key != "DRAW"));
    }
    else if (Key == "DRAW_EFFECT")
    {
        m_Block.m_Switches.push_back(ReadEffectSwitch(Line));
    }
    else if (Key == "DRAW_WHITE_BOOK")
    {
        m_Block.m_Books.push_back(ReadBook(Line));
    }
    else if (Key == "TIME_CURVE" || Key == "CAMERA_BLUR_CURVE")
    {
        const std::string File = Line.GetText(0);
        const auto Kind = Key == "TIME_CURVE" ? EventCurveLine::Kind::Time : EventCurveLine::Kind::CameraBlur;
        m_Block.m_CurveLines.push_back({ Kind, File.substr(0, File.rfind('.')), Line.GetFloat(1), Line.GetFloat(2), {} });
    }
    else if (Key == "APP_VALUE_CURVE")
    {
        // The file's name says which of the four numbers of the colour it is, "value0" to "value3", and without that it is the last one
        // (0x1403797E0, read). No scene names one of the others.
        const std::string File = Line.GetText(2);
        const EventActorLine Who = { Line.GetText(0), Line.GetInt(1) };
        const std::string Curve = File.substr(0, File.rfind('.'));
        m_Block.m_CurveLines.push_back({ EventCurveLine::Kind::ColorAlpha, Curve, Line.GetFloat(3), Line.GetFloat(4), Who });
    }
    else if (Key == "OBJ_MESSAGE")
    {
        m_Block.m_Messages.push_back(
            { { Line.GetText(0), Line.GetInt(1) }, Line.GetFloat(2), Line.GetInt(3), Line.GetInt(4), Line.GetInt(5) });
    }
    else if (Key == "CHARA_BONE_EXEC")
    {
        ReadSwing(Line, m_Block.m_Models);
    }
    else if (Key == "EFFECT" || Key == "G_EFFECT")
    {
        m_Block.m_Effects.push_back(ReadEffect(Line));
        m_pPlace = &m_Block.m_Effects.back().m_Place;
    }
    else if (Key == "SCREEN")
    {
        m_Block.m_Cards.push_back({ Line.GetText(0), Line.GetSeconds(1), Line.GetSeconds(2) });
    }
    else if (Key == "Z_NEAR")
    {
        m_Block.m_NearClip = Line.GetFloat(0);
    }
    else if (Key == "EFFECT_SPEED")
    {
        m_Block.m_EffectSpeed = Line.GetFloat(0, 1.0f);
    }
    else if (Key == "END_CUT")
    {
        m_Block.m_bIsLast = true;
    }
    else if (Line.GetCount() >= kWordsOfModel && !IsKnownKey(Key))
    {
        m_Block.m_Models.push_back(ReadModel(Line, m_Block.m_Models));
        m_pPlace = &m_Block.m_Models.back().m_Place;
    }
    else if (Key != "CUT_NAME" && Key != "TRANSLUCENT_SORT")
    {
        m_pPlace = nullptr;
        m_Result.m_UnbuiltLines.insert(Key);
    }
}

EventSceneText ReadEventSceneText(std::span<const uint8_t> File)
{
    TextReader Reader;

    for (const EventSceneLine& Line : SplitLines(File))
    {
        Reader.Read(Line);
    }

    return std::move(Reader.m_Result);
}
