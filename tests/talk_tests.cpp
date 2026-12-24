/**
 * @brief Checks of what is said over a map, without game files: the order of the radio, how long its lines stay, the tags of the texts.
 * Ours: the texts in here are written for the test. A failed check prints its line; the exit code is the number of failures.
 */
#include <array>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/AreaMaps.h"
#include "game/MapSigns.h"
#include "game/BookParts.h"
#include "game/ButtonSigns.h"
#include "game/CCaptionText.h"
#include "game/CItemDatabase.h"
#include "game/CPlayerParam.h"
#include "game/CScriptMan.h"
#include "game/CaptionTexts.h"
#include "game/GameMenus.h"
#include "game/GameProgress.h"
#include "game/InfoWindow.h"
#include "game/InputManager.h"
#include "game/ItemUse.h"
#include "game/LargeMapScreen.h"
#include "game/MenuScreen.h"
#include "game/QuestTable.h"
#include "game/QuickMagicScreen.h"
#include "game/RadioPlayer.h"
#include "game/RadioTexts.h"
#include "game/RadioWindow.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptCommands.h"
#include "game/ScriptManager.h"
#include "game/ShopMenu.h"
#include "game/ShopRegister.h"
#include "game/SystemHome.h"
#include "game/SystemHomeScreen.h"
#include "game/SystemShort.h"
#include "game/SystemShortScreen.h"
#include "game/TalkPages.h"
#include "game/TalkPlayer.h"
#include "game/TalkTexts.h"
#include "game/TextTable.h"
#include "game/TextTags.h"
#include "game/UIManager.h"
#include "game/VariableGauge.h"
#include "game/ViewCone.h"
#include "game/WeaponSpec.h"
#include "game/WhiteBookScreen.h"
#include "game/WordDatabase.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"

static int32_t s_Failures = 0;

#define CHECK(Condition) Check((Condition), #Condition, __LINE__)

static void Check(bool Passed, const char* Condition, int32_t Line)
{
    if (!Passed)
    {
        printf("line %d: %s\n", Line, Condition);
        ++s_Failures;
    }
}

static constexpr float kFrame = 1.0f / 64.0f; // sums of it are exact

/** @brief A window that writes down what it is told. A bar in a text ends a line, and a voice plays as long as it is told to. */
class FakeView final : public RadioView
{
public:
    void OpenWindow(int32_t Talker) override
    {
        m_bIsOpen = true;
        m_Log += "open" + std::to_string(Talker) + " ";
    }

    void CloseWindow(bool IsAtOnce) override
    {
        if (IsWindowOpen())
        {
            m_Log += IsAtOnce ? "hide " : "close ";
        }

        m_GoneAt = m_bIsOpen && !IsAtOnce ? m_Seconds + m_ClosingSeconds : m_GoneAt;
        m_bIsOpen = false;
    }

    bool IsWindowOpen(void) const override { return m_bIsOpen || m_Seconds < m_GoneAt; }
    bool IsWindowReady(void) const override { return m_bIsOpen; }
    void ShowText(int32_t, const std::string& Text) override { m_Log += "[" + Text + "] "; }

    std::vector<std::string> BreakText(const std::string& Text) const override
    {
        std::vector<std::string> Lines;
        std::string_view Rest = Text;

        while (!Rest.empty())
        {
            Lines.emplace_back(TakeTextUntil(Rest, "|"));
        }

        return Lines;
    }

    void RunCalls(const std::string& Calls) override { m_Log += Calls.empty() ? "" : Calls + " "; }

    SoundHandle PlayVoice(const std::string& Line) override
    {
        m_Log += "voice:" + Line + " ";
        m_VoiceEnd = m_Seconds + m_VoiceSeconds;

        return m_VoiceSeconds > 0.0f ? SoundHandle{ 1 } : SoundHandle{};
    }

    void StopVoice(SoundHandle) override {}
    bool IsVoicePlaying(SoundHandle Voice) const override { return Voice && m_Seconds < m_VoiceEnd; }
    float GetVoiceDuration(SoundHandle Voice) const override { return Voice ? m_VoiceSeconds : 0.0f; }

    std::string TakeLog(void) { return std::exchange(m_Log, {}); }

    float m_Seconds = 0.0f;
    float m_ClosingSeconds = 0.0f; // how long its picture of closing takes
    float m_GoneAt = 0.0f;
    float m_VoiceSeconds = 0.0f;

private:
    std::string m_Log;
    float m_VoiceEnd = 0.0f;
    bool m_bIsOpen = false;
};

/** @brief A radio with the texts of a test, which come as a file would: columns between bars, a row a line. */
class Radio
{
public:
    explicit Radio(const char* Rows) : m_Player(m_View, m_Texts) { CHECK(m_Texts.Read(Rows)); }

    /** @brief Lets time pass and says when the log had something new, in frames. */
    int32_t RunUntil(const char* Text, int32_t MostFrames = 2000)
    {
        for (int32_t Count = 1; Count <= MostFrames; ++Count)
        {
            Run(1);

            if (m_Seen.find(Text) != std::string::npos)
            {
                m_Seen.clear();
                return Count;
            }
        }

        return -1;
    }

    void Run(int32_t Frames)
    {
        for (int32_t Count = 0; Count < Frames; ++Count)
        {
            m_View.m_Seconds += kFrame;
            m_Player.Update(kFrame);
            const std::string New = m_View.TakeLog();
            m_Seen += New;
            m_All += New;
        }
    }

    std::string TakeAll(void)
    {
        m_All += m_View.TakeLog();
        m_Seen.clear();

        return std::exchange(m_All, {});
    }

    FakeView m_View;
    RadioTexts m_Texts;
    RadioPlayer m_Player;

private:
    std::string m_Seen;
    std::string m_All;
};

static int32_t ToFrames(float Seconds)
{
    return static_cast<int32_t>(std::lround(Seconds / kFrame));
}

static constexpr const char* kRows = "1\t-1\t0\tTIME\t\t2\t\tS1\tE1\t0\t7\tone\r\n"
                                     "\t\t\tTIME\t\t1\t\tS2\tE2\t0\t8\ttwo\r\n"
                                     "2\t-1\t1\tTIME\t\t1\t\tS3\tE3\t0\t7\tthree\r\n"
                                     "3\t-1\t4\tTIME\t\t1\t\tS4\tE4\t0\t7\tfour\r\n"
                                     "4\t-1\t4\tTIME\t\t1\t\tS5\tE5\t0\t7\tfive\r\n"
                                     "5\t6\t0\tSTREAM\tv5\t0.5\t\t\t\t0\t7\tsix\r\n"
                                     "6\t-1\t0\tTIME\t\t1\t\t\t\t1\t7\tnever\r\n"
                                     "\t\t\tTIME\t\t1\t\t\t\t0\t7\tseven\r\n"
                                     "7\t-1\t0\tSTREAM\tv7\t0.5\t\t\t\t0\t7\tabcdef|gh\r\n";

static void TestTexts(void)
{
    RadioTexts Texts;
    CHECK(Texts.Read(kRows));
    CHECK(Texts.GetCount() == 7);

    const RadioRecord* const pFirst = Texts.Find(1);
    CHECK(pFirst != nullptr && pFirst->m_Sentences.size() == 2 && pFirst->m_Next == RadioRecord::kNone);
    CHECK(pFirst->m_Sentences[1].m_Talker == 8 && pFirst->m_Sentences[1].m_Text == "two" && pFirst->m_Sentences[1].m_Seconds == 1.0f);

    const RadioRecord* const pFifth = Texts.Find(5);
    CHECK(pFifth->m_Next == 6 && pFifth->m_Sentences[0].m_bLastsAsVoice && pFifth->m_Sentences[0].m_Voice == "v5");
    CHECK(Texts.Find(6)->m_Sentences[0].m_bIsLeftOut);
    CHECK(Texts.Find(99) == nullptr);
}

/** @brief Two sentences by time: two frames to begin, 0.3 s for the letters, then the sentence's own seconds. */
static void TestTime(void)
{
    static constexpr float kComing = 0.3f;

    Radio Test(kRows);
    Test.m_Player.Ask(1);
    CHECK(Test.TakeAll() == "[one] S1 open7 ");
    CHECK(Test.m_Player.IsOpen());

    const int32_t Frames = Test.RunUntil("[two]");
    CHECK(std::abs(Frames - ToFrames(kComing + 2.0f)) <= 2);
    CHECK(Test.TakeAll() == "E1 [two] S2 ");

    CHECK(std::abs(Test.RunUntil("close") - ToFrames(kComing + 1.0f)) <= 2);
    CHECK(Test.TakeAll() == "E2 close ");
    Test.Run(2);
    CHECK(!Test.m_Player.IsOpen());
}

/** @brief A sentence that lasts as its voice, and then the number behind it. */
static void TestVoice(void)
{
    Radio Test(kRows);
    Test.m_View.m_VoiceSeconds = 3.0f;
    Test.m_Player.Ask(5);
    const int32_t Frames = Test.RunUntil("close");
    CHECK(std::abs(Frames - ToFrames(3.0f + 0.5f)) <= 3);
    CHECK(Test.TakeAll() == "[six] open7 voice:v5 close ");

    // The sentence that is left out does not count.
    CHECK(Test.RunUntil("open7") > 0);
    CHECK(Test.TakeAll() == "[seven] open7 ");
}

/**
 * @brief A line for its share of the letters, the last one with the seconds behind the voice. Retail does not count the last letter of a
 * text, nor the breaks: 5 and 1 of 7 here.
 */
static void TestPages(void)
{
    Radio Test(kRows);
    Test.m_View.m_VoiceSeconds = 8.0f;
    Test.m_Player.Ask(7);
    const int32_t First = Test.RunUntil("[gh]");
    CHECK(std::abs(First - ToFrames(0.3f + 8.0f * 5.0f / 7.0f)) <= 3);
    const int32_t Second = Test.RunUntil("close");

    // Its own time would be over a moment before the voice, which it waits for.
    CHECK(std::abs(First + Second - ToFrames(8.0f)) <= 4);

    // In a translation every line stays for a second at least, whatever the voice says; here there is none.
    Radio Short(kRows);
    Short.m_Player.SetTranslated(true);
    Short.m_Player.Ask(7);
    CHECK(std::abs(Short.RunUntil("[gh]") - ToFrames(0.3f + 1.0f)) <= 3);
}

static void TestOrder(void)
{
    // As important as the one that is on: after its sentence, and the rest of that one is only called.
    Radio Test(kRows);
    Test.m_Player.Ask(1);
    Test.TakeAll();
    Test.m_Player.Ask(2);
    CHECK(Test.TakeAll().empty());
    Test.RunUntil("three");
    CHECK(Test.TakeAll() == "E1 S2 E2 [three] S3 ");

    // Less important: never heard, but called at once.
    Test.m_Player.Ask(1);
    CHECK(Test.TakeAll() == "S1 E1 S2 E2 ");

    // The most important kind cuts it off, and the next of that kind waits.
    Test.m_Player.Ask(3);
    CHECK(Test.TakeAll() == "E3 hide [four] S4 open7 ");
    Test.m_Player.Ask(4);
    Test.m_Player.Ask(2);
    CHECK(Test.TakeAll() == "S3 E3 ");
    Test.RunUntil("[five]");
    CHECK(Test.TakeAll() == "E4 close [five] S5 open7 ");

    // A number that nobody has written changes nothing.
    Test.m_Player.Ask(99);
    CHECK(Test.TakeAll().empty());
}

static void TestClose(void)
{
    Radio Test(kRows);
    Test.m_Player.Ask(1);
    Test.m_Player.Ask(2);
    Test.TakeAll();
    Test.m_Player.CloseAll();
    CHECK(Test.TakeAll() == "S3 E3 E1 S2 E2 ");
    Test.Run(3);
    CHECK(Test.TakeAll() == "close " && !Test.m_Player.IsOpen());

    // After the sentence: the rest of the number is only called.
    Test.m_Player.Ask(1);
    Test.TakeAll();
    Test.m_Player.CloseAfterSentence(true);
    Test.RunUntil("close");
    CHECK(Test.TakeAll() == "E1 S2 E2 close ");

    // What waits comes after a close that is not for all.
    Test.Run(3);
    Test.m_Player.Ask(1);
    Test.m_Player.Ask(2);
    Test.TakeAll();
    Test.m_Player.Close(true);
    CHECK(Test.TakeAll() == "E1 S2 E2 hide " && !Test.m_Player.IsOpen());
    CHECK(Test.RunUntil("[three]") <= 13);

    // A window that needs some frames to close is told so only once.
    Test.m_Player.CloseAll();
    Test.Run(3);
    Test.TakeAll();
    Test.m_View.m_ClosingSeconds = 0.25f;
    Test.m_Player.Ask(1);
    Test.RunUntil("close");
    Test.Run(ToFrames(0.5f));
    const std::string All = Test.TakeAll();
    CHECK(All.find("close") != std::string::npos && All.find("close") == All.rfind("close") && !Test.m_Player.IsOpen());
}

/** @brief What is on sale: nine shops, a thing only once, and no goods where weapons are made better. */
static void TestShops(void)
{
    ShopRegister& Shops = ShopRegister::GetInstance();
    Shops.Clear();
    CHECK(Shops.Find(0) == nullptr && !Shops.AddItem(0, 5, 1.0f));
    CHECK(Shops.Set(0, ShopRegister::Kind::Items, 1) && !Shops.Set(9, ShopRegister::Kind::Items, 1));
    CHECK(Shops.AddItem(0, 5, 1.0f) && Shops.AddItem(0, 6, -1.0f) && Shops.AddItem(0, 5, 0.8f));
    CHECK(Shops.Find(0)->m_Items.size() == 2 && Shops.Find(0)->m_Items[0].m_PriceRate == 0.8f && Shops.Find(0)->m_Items[1].m_PriceRate == 0.0f);

    Shops.SetTitle(0, 11);
    CHECK(Shops.Find(0)->m_Title == 1);
    CHECK(Shops.Set(1, ShopRegister::Kind::Weapons, 1) && !Shops.AddItem(1, 5, 1.0f) && !Shops.Set(0, ShopRegister::Kind::Weapons, 1));
    CHECK(Shops.Set(0, ShopRegister::Kind::Items, 1) && Shops.Find(0)->m_Items.empty());
}

static void TestTags(void)
{
    CHECK(ExpandTextTags("plain") == "plain");
    CHECK(ExpandTextTags("a <NIER> b") == "a NIER b");
    CHECK(ExpandTextTags("<FONT=ITALIC>word</FONT> end") == "word end");
    CHECK(ExpandTextTags("1 < 2") == "1 < 2");
    CHECK(ExpandTextTags("").empty());
    CHECK(CountCharacters("a\xC3\xA9\xE3\x81\x82") == 3);

    // The numbers go to the tags in the order of the text. There is no table of things in a test.
    static constexpr int32_t kNumbers[] = { 12, 1234, 900 };
    CHECK(ReplaceTextTags("<NUM> of <DEC_1><ALT=-1>x</ALT> <NIER> 1 < 2", kNumbers) == "12 of 12.34<ALT=-1>x</ALT> NIER 1 < 2");
    CHECK(ReplaceTextTags("<ITEM>", kNumbers) == "<ERROR UNDEFINED ITEM ID = 12>");
    CHECK(ReplaceTextTags("<NUM>", {}) == "<NUM>");

    const InfoWindowText Asked = ParseInfoWindowText("", "Sure?\n<ALT=-1,<CB=Yes,1>>Aye</ALT>\n<@ALT=205>Nay</ALT>\n");
    CHECK(Asked.m_Text == "Sure?\n" && Asked.m_Choices == std::vector<std::string>({ "Aye", "Nay" }));
    CHECK(Asked.m_Results.size() == 2 && Asked.m_Results[0].m_Calls == "<CB=Yes,1>" && Asked.m_Results[0].m_Next == -1);
    CHECK(Asked.m_Results[1].m_Calls.empty() && Asked.m_Results[1].m_Next == 205);
}

/** @brief A script says one number and waits for it, then another, and goes on. The texts call it back. */
static void TestCommands(void)
{
    static constexpr std::string_view kScript = "function talk() _SetRadioStopEnableInScriptEvent(0) _StartRadio(21) _SetRadio(22) end";
    static constexpr const char* kTexts = "21\t-1\t0\tTIME\t\t1\t\t<CB=Begun,7,2.5,word>\t<FLAG=B,5,TRUE>\t0\t7\tone\r\n"
                                          "22\t-1\t0\tTIME\t\t1\t\t\t<CB=Over>\t0\t7\ttwo\r\n";
    RadioWindow& Radio = RadioWindow::GetInstance();
    ScriptCallbacks& Callbacks = ScriptCallbacks::GetInstance();
    ScriptManager Machine;
    Callbacks.Clear();
    Radio.ReadTexts(kTexts);

    CHECK(Machine.Open());
    Machine.Register(GetTalkCommands());
    CHECK(Machine.RunChunk({ reinterpret_cast<const uint8_t*>(kScript.data()), kScript.size() }, "test"));
    CHECK(Machine.Begin("talk"));

    int32_t Frames = 0;

    while (Machine.Resume() && Frames < 1000)
    {
        Radio.Update(kFrame);
        ++Frames;
    }

    CHECK(std::abs(Frames - ToFrames(1.3f)) <= 4);
    CHECK(!Radio.EndsInEvents() && Radio.IsOpen());
    CHECK(GameProgress::GetInstance().IsFlagOn(GameProgress::Set::Game, 5));

    std::optional<ScriptCallbacks::Call> Call = Callbacks.TakeNext(false);
    CHECK(Call && Call->m_Function == "Begun" && Call->m_Arguments.m_Count == 4);

    if (Call)
    {
        ScriptValues& Arguments = Call->m_Arguments;
        CHECK(Arguments[0].GetInt() == -1 && Arguments[1].GetInt() == 7 && Arguments[2].GetFloat() == 2.5f);
        CHECK(std::string(Arguments[3].GetText()) == "word");
    }

    CHECK(!Callbacks.TakeNext(false));
    Radio.CloseAll();
    Call = Callbacks.TakeNext(false);
    CHECK(Call && Call->m_Function == "Over");
}

/** @brief The parts of a text: pages, stops, waits and choices; a bar ends a line here. */
static void TestTalkPages(void)
{
    const auto Break = [](const std::string& Text) { return FakeView().BreakText(Text); };

    const std::vector<TalkPage> Plain = MakeTalkPages("one|two|three", 2, Break);
    CHECK(Plain.size() == 2 && Plain[0].m_Pieces[0].m_Text == "one\ntwo" && Plain[1].m_Pieces[0].m_Text == "three");
    CHECK(Plain[0].m_Pieces[0].m_Stop == TalkStop::Page);

    const std::vector<TalkPage> Tags = MakeTalkPages("a<STOP>|b<WAIT=1.5>c<PAGE>\nd|<LIST=7>yes</LIST>\n<LIST>no</LIST>", 5, Break);
    CHECK(Tags.size() == 2 && Tags[0].m_Pieces.size() == 3 && Tags[1].m_Pieces.size() == 1);
    CHECK(Tags[0].m_Pieces[0].m_Text == "a" && Tags[0].m_Pieces[0].m_Stop == TalkStop::Button);
    CHECK(Tags[0].m_Pieces[1].m_Text == "a\nb" && Tags[0].m_Pieces[1].m_Seconds == 1.5f);
    CHECK(Tags[0].m_Pieces[2].m_Text == "a\nbc" && Tags[1].m_Pieces[0].m_Text == "d");
    CHECK(Tags[1].m_Pieces[0].m_Stop == TalkStop::Choice && Tags[1].m_Choices.size() == 2);
    CHECK(Tags[1].m_Choices[0].m_Talk == 7 && Tags[1].m_Choices[0].m_Text == "yes" && Tags[1].m_Choices[1].m_Talk == TalkChoice::kEnds);

    CHECK(MakeTalkPages("", 5, Break).size() == 1);
}

/** @brief A window for talks that writes down what it is told. */
class FakeTalkView final : public TalkView
{
public:
    void OpenWindow(TalkWindowKind Kind, bool) override
    {
        m_bIsOpen = true;
        m_Log += "open" + std::to_string(static_cast<int32_t>(Kind)) + " ";
    }

    void CloseWindow(bool IsAtOnce) override
    {
        m_bIsOpen = false;
        m_Log += IsAtOnce ? "hide " : "close ";
    }

    bool IsWindowReady(void) const override { return m_bIsOpen; }
    bool IsWindowOpen(void) const override { return m_bIsOpen; }
    void ShowTalker(int32_t Talker) override { m_Talker = Talker; }
    void ShowText(const std::string& Text) override { m_Log += Text.empty() ? "" : "[" + Text + "] "; }
    std::vector<std::string> BreakText(const std::string& Text) const override { return FakeView().BreakText(Text); }
    void SetWaitIcon(bool IsShown) override { m_bWaits = IsShown; }
    void ShowChoices(const std::vector<TalkChoice>& Choices) override { m_ChoiceCount = Choices.size(); }
    void SetMarked(int32_t Choice) override { m_Marked = Choice; }
    int32_t FindChoiceAt(float, float) const override { return -1; }
    void PlaySe(TalkSound) override {}

    void RunCalls(const std::string& Calls, int32_t Speaker) override
    {
        m_Log += Calls.empty() ? "" : Calls + std::to_string(Speaker) + " ";
    }

    SoundHandle PlayVoice(const std::string& Line) override
    {
        m_Log += "voice:" + Line + " ";
        m_bIsPlaying = true;

        return { 1 };
    }

    void StopVoice(SoundHandle) override { m_bIsPlaying = false; }
    bool IsVoicePlaying(SoundHandle) const override { return m_bIsPlaying; }
    void AnswerScript(int32_t Place) override { m_Log += "place" + std::to_string(Place) + " "; }
    void ShowTalkers(const TalkRecord* pRecord) override { m_Talkers += pRecord ? std::to_string(pRecord->m_Number) + " " : "none "; }
    void OnVoiceEnd(void) override { ++m_VoiceEnds; }
    void ShowSpeaking(const TalkSentence*) override {}
    void HoldGame(bool IsHeld) override { m_Log += IsHeld ? "hold " : "free "; }

    std::string TakeLog(void) { return std::exchange(m_Log, {}); }

    int32_t m_Talker = -1;
    int32_t m_Marked = -1;
    size_t m_ChoiceCount = 0;
    bool m_bWaits = false;
    bool m_bIsPlaying = false;
    std::string m_Talkers;
    int32_t m_VoiceEnds = 0;

private:
    std::string m_Log;
    bool m_bIsOpen = false;
};

/** @brief A talk with two sentences and choices, one that keeps its text, one that goes on alone, and one with its voice. */
static void TestTalk(void)
{
    static constexpr const char* kTexts =
        "1\t2\t0\t2\t0\tv1\t\t\tS1:\tE1:\t0\t50\t60\t0\t3\tone<STOP>|more\r\n"
        "\t\t\t\t\t\t\t\tS2:\tE2:\t-1\t0\t61\t0\t4\ttwo\r\n"
        "2\t\t0\t1\t0\t\t\t\tS3:\tE3:\t-1\t0\t0\t0\t5\task|<LIST=3>yes</LIST>\n<LIST=99>no</LIST>\r\n"
        "3\t\t2\t1\t0\tv3\t\t\tS4:\tE4:\t-1\t0\t0\t0\t5\t\r\n"
        "4\t\t1\t1\t0\t\t\t\t\t\t-1\t0\t0\t0\t5\tup\r\n"
        "\t\t\t\t\t\t\t\t\t\t-1\t0\t0\t0\t5\tdown\r\n"
        "5\t\t3\t1\t0\tv5\t\t\t\t\t-1\t0\t0\t0\t5\talone\r\n"
        "6\t\t0\t1\t0\t\t\t\t\t\t-1\t0\t0\t0\t-1\twhich\n<SCRIPT=0>a</SCRIPT>\n<SCRIPT=1>b</SCRIPT>\r\n";
    TalkTexts Texts;
    FakeTalkView View;
    TalkPlayer Player(View, Texts);
    CHECK(Texts.Read(kTexts) && Texts.GetCount() == 6);
    CHECK(Texts.Find(1)->m_Reach == TalkRecord::Reach::Far && Texts.Find(1)->m_Sentences[0].m_Listener == 50);

    MenuInput None;
    None.m_bIsActive = true;
    MenuInput Next = None;
    Next.m_PadDecide = BUTTON_PRESSED;
    MenuInput Down = None;
    Down.m_PadDown = BUTTON_PRESSED;

    const auto Run = [&](const MenuInput& First, int32_t Frames = 5)
    {
        Player.Update(First, kFrame);

        for (int32_t Count = 1; Count < Frames; ++Count)
        {
            Player.Update(None, kFrame);
        }

        return View.TakeLog();
    };

    CHECK(!Player.Start(99) && !Player.IsOpen());
    Player.SetWindowKind(5);
    CHECK(Player.Start(1) && Player.IsOpen());
    CHECK(Run(None, 200) == "S1:60 hold open5 voice:v1 [one] " && View.m_bWaits && View.m_Talker == 3);
    CHECK(Run(Next) == "[one\nmore] " && View.m_bWaits && View.m_bIsPlaying);
    CHECK(Run(Next) == "E1:60 S2:61 [two] " && !View.m_bIsPlaying && View.m_Talker == 4);

    // The number behind it, in the same window. The button chooses nothing before something is marked.
    CHECK(Run(Next) == "E2:61 S3:0 [ask] " && View.m_ChoiceCount == 2 && !View.m_bWaits);
    CHECK(Run(Next).empty() && View.m_Marked == -1);
    CHECK(Run(Down).empty() && View.m_Marked == 0);

    // The talk that was chosen has only a call, which comes when the window goes.
    CHECK(Run(Next, 20) == "E3:0 S4:0 voice:v3 E4:0 close free " && !Player.IsOpen() && View.m_ChoiceCount == 0);

    CHECK(Player.Start(4));
    Run(None);
    CHECK(Run(Next) == "[up\ndown] ");
    Player.Close(true);
    CHECK(View.TakeLog() == "hide free " && !Player.IsOpen());

    // It goes on when the voice is over.
    CHECK(Player.Start(5));
    Run(None, 100);
    const int32_t Ends = View.m_VoiceEnds;
    CHECK(Player.IsOpen());
    View.m_bIsPlaying = false;
    CHECK(Run(None) == "close free " && !Player.IsOpen());

    // Who speaks hears that the voice is over, once for each sentence; and all of a talk when it begins and ends.
    CHECK(View.m_VoiceEnds == Ends + 1 && View.m_Talkers == "1 2 3 none 4 none 5 none ");

    // A list that a script has made: it hears which place was chosen.
    CHECK(Player.Start(6));
    Run(None);
    Run(Down);
    Run(Down);
    CHECK(View.m_Marked == 1 && Run(Next) == "place1 close free " && !Player.IsOpen());
}

/** @brief Writes down when captions come and go. */
class FakeCaptionView final : public CaptionView
{
public:
    void OpenCaption(CaptionSentence::Place Place, const std::string& Text) override
    {
        m_Log += "open" + std::to_string(static_cast<int32_t>(Place)) + ":" + Text + " ";
    }

    void CloseCaption(bool IsAtOnce) override { m_Log += IsAtOnce ? "hide " : "close "; }

    std::string TakeLog(void) { return std::exchange(m_Log, {}); }

private:
    std::string m_Log;
};

/** @brief The times count from the beginning of the caption, and there are two pairs of them. */
static void TestCaptions(void)
{
    static constexpr const char* kTexts = "7\t3\t26\t4294967295\t0\t2\t1\t4\t0.5\t0.5\t0\tone\r\n"
                                          "\t1\t26\t4294967295\t1\t2\t1\t2\t0.5\t0.5\t1\tnever\r\n"
                                          "\t1\t26\t4294967295\t3\t5\t6\t7\t0.5\t1\t0\ttwo\r\n";
    CaptionTexts Texts;
    FakeCaptionView View;
    CCaptionText Clock(View, Texts);
    CHECK(Texts.Read(kTexts) && Texts.Find(7)->m_Sentences.size() == 3);

    // The files of scenes say the place only in the first row.
    CaptionTexts OfScene;
    CHECK(OfScene.Read("0\t2\t26\t1\t1\t2\t1\t2\t\t\t\tOne\r\n\t\t\t\t3\t4\t3\t5\t\t\t\tTwo\r\n"));
    const std::vector<CaptionSentence>& Said = OfScene.GetFirst()->m_Sentences;
    CHECK(Said.size() == 2 && Said[1].m_Place == CaptionSentence::Place::Board && Said[1].m_Ends[1] == 5.0f && Said[1].m_Text == "Two");

    // What has happened at the end of a time, in quarters of a second.
    static constexpr float kStep = 0.25f;
    const auto RunTo = [&](float& Now, float End)
    {
        for (; Now < End; Now += kStep)
        {
            Clock.Update(kStep);
        }

        return View.TakeLog();
    };

    float Now = 0.0f;
    CHECK(!Clock.Start(8) && Clock.Start(7) && Clock.IsPlaying());
    View.TakeLog();
    CHECK(RunTo(Now, 1.75f) == "open3:one " && RunTo(Now, 2.0f) == "close " && RunTo(Now, 2.75f).empty());
    CHECK(RunTo(Now, 3.0f) == "open1:two " && RunTo(Now, 5.0f) == "close " && Clock.IsPlaying());
    RunTo(Now, 6.0f);
    CHECK(!Clock.IsPlaying());

    Now = 0.0f;
    Clock.SetVoices(1);
    Clock.Start(7);
    View.TakeLog();
    CHECK(RunTo(Now, 0.75f).empty() && RunTo(Now, 1.0f) == "open3:one " && RunTo(Now, 4.0f) == "close ");
    Clock.Close(true);
    CHECK(View.TakeLog() == "hide " && !Clock.IsPlaying());
}

/** @brief The marks on the gauge of the magic power. The numbers are powers of two, so that all sums are exact. */
static void TestMagicGaugeMarks(void)
{
    using snow::Wish;

    static constexpr auto kLance = static_cast<Wish>(static_cast<int32_t>(Wish::FirstMagic) + 1);
    static constexpr size_t kLastMark = MagicGaugeMarks::kCount - 1;

    const auto Count = [](const MagicGaugeMarks& Gauge)
    { return std::ranges::count_if(Gauge.Get(), [](const std::optional<float>& Mark) { return Mark.has_value(); }); };

    MagicGaugeMarks Gauge;
    MagicGaugeMarks::State Now;
    Now.m_Power = Now.m_MostPower = 64.0f;
    Now.m_Length = 0.5f;
    Now.m_bIsNewLength = true;

    // Before the first magic there is none, and the blast has none.
    Gauge.Update(Now);
    CHECK(Count(Gauge) == 0);
    Now.m_bIsNewLength = false;
    Now.m_Last = Wish::FirstMagic;
    Now.m_Cost = 1.0f;
    Gauge.Update(Now);
    CHECK(Count(Gauge) == 0);

    // One that is charged: what is left now, and after each of the steps for which there is enough.
    Now.m_Last = kLance;
    Now.m_Cost = Now.m_SetAside = 16.0f;
    Now.m_StepCost = 8.0f;
    Now.m_Steps = 8;
    Gauge.Update(Now);
    CHECK(Count(Gauge) == 6 && Gauge.Get()[kLastMark] == 0.375f && Gauge.Get()[kLastMark - 1] == 0.3125f && !Gauge.Get()[1]);

    // With only three steps no more than three; and power that comes back takes them along.
    MagicGaugeMarks Fewer;
    Now.m_Steps = 3;
    Fewer.Update(Now);
    CHECK(Count(Fewer) == 3 && Fewer.Get()[kLastMark] == 0.375f);
    Now.m_Power = 72.0f;
    Fewer.Update(Now);
    CHECK(Count(Fewer) == 3 && Fewer.Get()[kLastMark] == 0.4375f);
    Now.m_Power = 32.0f;
    Fewer.Update(Now);
    CHECK(Fewer.Get()[kLastMark] == 0.4375f);

    // When it is over, one mark says what it costs; the blast leaves that as it is, and so does a longer bar.
    Now.m_Steps = 0;
    Now.m_SetAside = 0.0f;
    Fewer.Update(Now);
    CHECK(Count(Fewer) == 1 && Fewer.Get()[0] == 0.125f);
    Now.m_Last = Wish::FirstMagic;
    Now.m_Cost = 1.0f;
    Now.m_Length = 1.0f;
    Now.m_bIsNewLength = true;
    Fewer.Update(Now);
    CHECK(Count(Fewer) == 1 && Fewer.Get()[0] == 0.25f);
}

/** @brief A gauge at the first level, whose whole bar is 0.24 long: a loss, a second one while the first still shows, and a gain. */
static void TestGauge(void)
{
    static constexpr float kLength = 0.24f;
    static constexpr float kNearEnough = 0.002f; // a frame more or less

    VariableGauge Gauge(VariableGauge::kPlayerLife);
    const auto Run = [&Gauge](float Seconds, float Share)
    {
        for (int32_t Frame = 0; Frame < ToFrames(Seconds); ++Frame)
        {
            Gauge.Update(kFrame, Share, 0.0f);
        }
    };
    const auto IsAt = [&Gauge](float Bar, float Lag)
    {
        const BattleGaugeWidget& Widget = Gauge.GetWidget();

        return std::abs(Widget.GetShare() - Bar) < kNearEnough && std::abs(Gauge.GetWidget().GetLag().m_Value - Lag * kLength) < kNearEnough;
    };

    // Closed, it follows nothing. Open, it has its value at once.
    Run(0.1f, 0.3f);
    CHECK(Gauge.GetLength() == 1.0f);
    Gauge.Open();
    Run(0.1f, 1.0f);
    CHECK(std::abs(Gauge.GetLength() - kLength) < 0.0001f && IsAt(1.0f, 1.0f));

    // What is lost is gone at once; the bar behind waits a second and takes 0.8 seconds for a whole one.
    Run(0.9f, 0.5f);
    CHECK(IsAt(0.5f, 1.0f));
    Run(0.3f, 0.5f);
    CHECK(IsAt(0.5f, 0.75f));
    Run(0.3f, 0.5f);
    CHECK(IsAt(0.5f, 0.5f));

    // What comes back takes two seconds for a whole one.
    Run(0.5f, 1.0f);
    CHECK(IsAt(0.75f, 0.75f));
    Run(0.6f, 1.0f);
    CHECK(IsAt(1.0f, 1.0f));

    // Another frame with the same value changes nothing, and an open one is not opened again.
    Gauge.Open();
    Run(0.1f, 1.0f);
    CHECK(IsAt(1.0f, 1.0f));
}

/** @brief The pages about playing: the numbers of the windows begin with 2000. */
static void TestTutorials(void)
{
    static constexpr std::string_view kScript = "_SetTutorial(2000) _SetTutorial(2074) _SetTutorial(1999) _SetTutorial(2128)";

    GameProgress::GetInstance().StartNewGame();
    ScriptManager Machine;
    CHECK(Machine.Open());
    Machine.Register(GetTalkCommands());
    CHECK(Machine.RunChunk({ reinterpret_cast<const uint8_t*>(kScript.data()), kScript.size() }, "test"));

    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    CHECK(Data.m_Tutorials[0] == 1 && Data.m_Tutorials[1] == 1ull << 10);
}

/** @brief The same number in a text is a key or a button of the pad, by what was used last. */
static void TestSigns(void)
{
    static constexpr uint32_t kFirstKey = 244;
    static constexpr uint32_t kPadA = 100;
    static constexpr uint32_t kNoSign = 124;

    ButtonSigns& Signs = ButtonSigns::GetInstance();
    InputManager& Input = InputManager::GetInstance();
    ButtonSigns::Settings Settings;
    Settings.m_PadButtons = { 5, 0xFF };
    Settings.m_Keys = { static_cast<uint8_t>(tp::hid::KeyCode::F), 200 };
    Signs.SetSettings(Settings);

    const auto Use = [&Input](bool HasKey, bool HasButton)
    {
        tp::hid::Keyboard::KeySet Keys;
        std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads;
        Pads[0].m_bIsConnected = true;
        Input.Update(Keys, {}, Pads, true);
        Input.Update(Keys, {}, Pads, true);
        Keys.set(static_cast<size_t>(tp::hid::KeyCode::W), HasKey);
        Pads[0].m_Buttons = HasButton ? tp::hid::PAD_A : 0;
        Input.Update(Keys, {}, Pads, true);
    };

    Use(true, false);
    CHECK(!Input.IsPadInUse() && Signs.GetSignOfAction(0) == kFirstKey + static_cast<uint32_t>(tp::hid::KeyCode::F));
    const uint32_t Revision = Signs.GetRevision();

    // Nothing pressed changes nothing.
    Use(false, false);
    CHECK(!Input.IsPadInUse() && Signs.GetRevision() == Revision);

    Use(false, true);
    CHECK(Input.IsPadInUse() && Signs.GetSignOfAction(0) == kPadA && Signs.GetSignOfAction(1) == kNoSign);
    CHECK(Signs.GetRevision() != Revision);

    Use(true, false);
    CHECK(!Input.IsPadInUse());
    CHECK(Signs.FindName(kPadA) == nullptr); // without the game's files there are no names
}

/** @brief A head that looks along z, from a height of two metres. */
static void TestView(void)
{
    static constexpr float kQuarter = 0.25f * std::numbers::pi_v<float>;

    const ViewCone View = { 10.0f, kQuarter, 0.5f * kQuarter };
    tp::K_MATH::CMatrix Head = tp::K_MATH::MakeRotationY(0.0f);
    Head.SetColumn(tp::K_MATH::kTranslationColumn, { 1.0f, 2.0f, 3.0f });

    CHECK(View.Contains(Head, { 1.0f, 2.0f, 12.9f }) && !View.Contains(Head, { 1.0f, 2.0f, 13.1f }));
    CHECK(View.Contains(Head, { 5.9f, 2.0f, 8.0f }) && !View.Contains(Head, { 6.1f, 2.0f, 8.0f }));
    CHECK(View.Contains(Head, { 1.0f, 4.0f, 8.0f }) && !View.Contains(Head, { 1.0f, 4.2f, 8.0f }));
    CHECK(!View.Contains(Head, { 1.0f, 2.0f, 1.0f }) && !View.Contains(Head, { 1.0f, 5.0f, 3.0f }));
}

/** @brief A file of three things, made up: one that heals half, one that is there once, and one that does something not built. */
static void TestItems(void)
{
    static constexpr int32_t kHead[] = { 0x445449, 20091028, 32, 0, 3, 0, 0, 0 };
    static constexpr ItemRecord kRecords[] = {
        { 5, ItemRecord::Flag_Usable, 0, 1, 2, 10, 100, 1, { { ItemEffect::Kind::LifePercent, 50.0f } } },
        { 6, 0x20, 0, 1, 2, -1, -1, 0, {} },
        { 7, ItemRecord::Flag_Usable, 0, 1, 2, 10, 100, 2, { { ItemEffect::Kind::Attack, 200.0f }, { ItemEffect::Kind::Seconds, 30.0f } } },
    };
    std::vector<uint8_t> Bytes(sizeof(kHead) + sizeof(kRecords));
    memcpy(Bytes.data(), kHead, sizeof(kHead));
    memcpy(Bytes.data() + sizeof(kHead), kRecords, sizeof(kRecords));

    CItemDatabase& Items = CItemDatabase::GetInstance();
    CHECK(!Items.Load(std::span(Bytes).first(Bytes.size() - 1)) && Items.Find(5) == nullptr);
    CHECK(Items.Load(Bytes) && Items.Find(5) != nullptr && Items.Find(4) == nullptr);
    CHECK(Items.Find(5)->GetMostCount() == 10 && Items.Find(6)->GetMostCount() == 1);
    CHECK(Items.Find(7)->GetEffectKinds() == 0x44 && Items.Find(7)->GetEffect(ItemEffect::Kind::Seconds) == 30.0f);
    CHECK(Items.Find(7)->GetEffect(ItemEffect::Kind::Life) == 0.0f && !ItemUse::IsUsable(*Items.Find(6)));

    // It heals only who is hurt, and then there is one less.
    GameProgress& Progress = GameProgress::GetInstance();
    CPlayerParam& Player = CPlayerParam::Get(0);
    Player.SetMaxLife(100);
    Player.SetLife(20);
    CHECK(!ItemUse::Use(5));
    Progress.SetItemCount(5, 3);
    Progress.SetItemCount(7, 1);
    CHECK(ItemUse::Use(5) && Player.GetLife() == 70 && Progress.GetItemCount(5) == 2);
    CHECK(ItemUse::Use(5) && Player.GetLife() == 100 && Progress.GetItemCount(5) == 1);
    CHECK(!ItemUse::Use(5) && Progress.GetItemCount(5) == 1 && !ItemUse::Use(7) && Progress.GetItemCount(7) == 1);

    Progress.SetItemCount(5, 0);
    Progress.SetItemCount(7, 0);
    Items.Clear();
}

/** @brief A menu that is there at once, and over when it is told so. */
class FakeMenu final : public MenuScreen
{
public:
    bool IsReady(void) const noexcept override { return m_bIsThere; }
    bool IsDone(void) const noexcept override { return m_bIsDone; }
    bool IsClosed(void) const noexcept override { return !m_bIsThere; }

    bool OnInitialize(State /*Next*/) override
    {
        m_bIsThere = true;
        ++m_OpenCount;

        return true;
    }

    bool OnFinalize(void) override
    {
        m_bIsThere = false;

        return true;
    }

    bool m_bIsThere = false;
    bool m_bIsDone = false;
    int32_t m_OpenCount = 0;
};

/** @brief Menus by their number: one opens once, and one that nobody has holds nobody up. */
static void TestMenus(void)
{
    using Menu = UIManager::Menu;

    UIManager& Menus = UIManager::GetInstance();
    tp::fwk::GameLoopTaskManager& Tasks = tp::fwk::GameLoopTaskManager::GetInstance();
    static FakeMenu s_Home; // it has to stay

    Menus.Open(Menu::Book);
    CHECK(!Menus.IsOpen(Menu::Book) && Menus.IsReady(Menu::Book) && Menus.IsDone(Menu::Book) && !Menus.IsAnyOpen());

    Menus.Register(Menu::Home, s_Home);
    CHECK(!Menus.IsOpen(Menu::Home) && !Menus.IsReady(Menu::Home) && Menus.CanPlayerOpen());
    Menus.Open(Menu::Home);
    Menus.Open(Menu::Home);
    CHECK(Menus.IsOpen(Menu::Home) && Menus.IsAnyOpen() && !Menus.CanPlayerOpen());

    Tasks.SystemUpdate();
    Tasks.SystemUpdate();
    CHECK(s_Home.m_OpenCount == 1 && Menus.IsReady(Menu::Home) && !Menus.IsDone(Menu::Home));

    // It is open until nothing of it is left.
    Menus.Close(Menu::Home);
    CHECK(Menus.IsOpen(Menu::Home));
    Tasks.SystemUpdate();
    Tasks.SystemUpdate();
    CHECK(!Menus.IsOpen(Menu::Home) && Menus.CanPlayerOpen());

    // The scripts' switches.
    static constexpr UIManager::Switch kOne = UIManager::Switch::Book;
    ScriptManager Machine;
    const auto Run = [&Machine](std::string_view Script)
    { return Machine.RunChunk({ reinterpret_cast<const uint8_t*>(Script.data()), Script.size() }, "menus"); };

    CHECK(Machine.Open());
    Machine.Register(GetMenuCommands());
    CHECK(Run("_SnowMenuDisactive(4) _SystemMenuDisactive()") && !Menus.IsAllowed(kOne));
    CHECK(Menus.IsAllowed(UIManager::Switch::Magic) && !Menus.CanPlayerOpen());
    CHECK(Run("_SnowMenuActive(4) _SystemMenuActive()") && Menus.IsAllowed(kOne) && Menus.CanPlayerOpen());
}

/** @brief A home menu that is there and gone at once, and writes down its sounds. */
class FakeHome final : public SystemHomeView
{
public:
    void Open(void) override { m_bIsShown = m_bHasPage = true; }
    void HidePage(void) override { m_bHasPage = false; }
    void ShowPage(void) override { m_bHasPage = true; }
    void Close(void) override { m_bIsShown = false; }
    bool IsOpened(void) const override { return m_bIsShown; }
    bool IsGone(void) const override { return !m_bIsShown; }
    void SetButtonLook(HomeButton Button, HomeLook Look) override { m_Looks[static_cast<size_t>(Button)] = Look; }
    std::optional<HomeButton> FindButtonAt(float X, float /*Y*/) const override
    {
        return X > 0.5f ? std::optional(HomeButton::Right) : std::nullopt;
    }

    void PlaySe(HomeSound Sound) override { m_LastSound = Sound; }
    void OpenInner(HomeEntry Which) override { m_Inner = Which; }
    HomePageResult UpdateInner(const MenuInput& /*Input*/, float /*Seconds*/) override { return m_InnerResult; }

    std::optional<HomeEntry> m_Inner;
    HomePageResult m_InnerResult = HomePageResult::Stays;
    bool m_bIsShown = false;
    bool m_bHasPage = false;
    std::array<HomeLook, 4> m_Looks = {};
    HomeSound m_LastSound = HomeSound::Close;
};

/** @brief A shop that is there and gone at once, and writes down what it is asked to show. */
class FakeShop final : public ShopMenuView
{
public:
    void Open(int32_t Title, bool MakesWeapons) override
    {
        m_Title = Title;
        m_bMakesWeapons = MakesWeapons;
        m_bIsShown = true;
    }

    void Close(void) override { m_bIsShown = false; }
    bool IsOpened(void) const override { return m_bIsShown; }
    bool IsGone(void) const override { return !m_bIsShown; }
    void ShowButtons(std::optional<int32_t> Marked) override { m_Button = Marked; }
    void OpenList(ShopMode) override { m_bHasList = true; }
    void CloseList(void) override { m_bHasList = false; }

    void ShowRows(ShopMode, std::span<const ShopRow> Rows, int32_t First, int32_t Marked, int32_t Sum) override
    {
        m_Rows.assign(Rows.begin(), Rows.end());
        m_First = First;
        m_Marked = Marked;
        m_Sum = Sum;
    }

    void ShowRefusal(void) override {}
    void ShowForged(int32_t, int32_t) override {}
    bool IsForgedShown(void) const override { return false; }
    void ShowQuestion(ShopMode, std::optional<int32_t> Marked) override { m_Answer = Marked; }
    int32_t FindButtonAt(float, float) const override { return -1; }
    int32_t FindPlaceAt(float, float) const override { return -1; }
    int32_t FindAnswerAt(float, float) const override { return -1; }
    bool IsConfirmAt(float, float) const override { return false; }
    int32_t FindCountArrowAt(float, float) const override { return m_Arrow; }
    void PlaySe(ShopSound Sound) override { m_LastSound = Sound; }

    int32_t m_Title = -1;
    bool m_bMakesWeapons = false;
    bool m_bIsShown = false;
    bool m_bHasList = false;
    std::optional<int32_t> m_Button;
    std::optional<int32_t> m_Answer;
    std::vector<ShopRow> m_Rows;
    int32_t m_First = 0;
    int32_t m_Marked = 0;
    int32_t m_Sum = 0;
    int32_t m_Arrow = 0; // under the pointer
    ShopSound m_LastSound = ShopSound::Back;
};

/** @brief Buying and selling: what is offered, how many, and for how much. */
static void TestShop(void)
{
    static constexpr float kStepSeconds = 1.0f / 60.0f;
    static constexpr int32_t kFramesUntilList = 20; // more than the 0.28 seconds
    static constexpr int32_t kHead[] = { 0x445449, 20091028, 32, 0, 4, 0, 0, 0 };
    static constexpr ItemRecord kRecords[] = {
        { 5, ItemRecord::Flag_Usable, 0, 1, 2, 10, 100, 0, {} },
        { 6, 0x20, 0, 1, 2, -1, 500, 0, {} },
        { 7, 0x08, 0, 1, 2, 30, 90, 0, {} },
        { 8, 0x20, 0, 1, 2, 40, 80, 0, {} },
    };
    std::vector<uint8_t> Bytes(sizeof(kHead) + sizeof(kRecords));
    memcpy(Bytes.data(), kHead, sizeof(kHead));
    memcpy(Bytes.data() + sizeof(kHead), kRecords, sizeof(kRecords));
    CHECK(CItemDatabase::GetInstance().Load(Bytes));

    GameProgress& Progress = GameProgress::GetInstance();
    Progress.AddMoney(1000 - Progress.GetData().m_Money);
    Progress.SetItemCount(5, 8);
    Progress.SetItemCount(7, 4);
    Progress.SetItemCount(8, 1);

    ShopRegister::Shop Shop;
    Shop.m_bIsThere = true;
    Shop.m_Title = 3;
    Shop.m_Items = { { 5, 1.5f }, { 6, 1.0f }, { 8, 1.0f }, { 99, 1.0f } };

    // A key that the player has is not on sale again, and none is bought back; the rate goes for both ways.
    const std::vector<ShopRow> ToBuy = ShopMenuRootSequence::MakeRowsToBuy(Shop);
    CHECK(ToBuy.size() == 2 && ToBuy[0].m_Item == 5 && ToBuy[0].m_Price == 150 && ToBuy[0].m_Owned == 8 && ToBuy[0].m_Most == 2);
    CHECK(ToBuy[1].m_Item == 6 && ToBuy[1].m_Price == 500 && ToBuy[1].m_Most == 1);

    const std::vector<ShopRow> ToSell = ShopMenuRootSequence::MakeRowsToSell(Shop);
    CHECK(ToSell.size() == 2 && ToSell[0].m_Item == 5 && ToSell[0].m_Price == 15 && ToSell[0].m_Most == 8);
    CHECK(ToSell[1].m_Item == 7 && ToSell[1].m_Price == 30);

    FakeShop View;
    ShopMenuRootSequence Menu(View);
    const auto Press = [&Menu](uint8_t MenuInput::*pButton)
    {
        MenuInput Input;
        Input.m_bIsActive = true;
        Input.*pButton = BUTTON_PRESSED;
        Menu.Update(Input, kStepSeconds);
    };
    const auto Wait = [&Menu](int32_t Frames)
    {
        MenuInput Nothing;
        Nothing.m_bIsActive = true;

        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            Menu.Update(Nothing, kStepSeconds);
        }
    };

    Menu.Start(Shop);
    Wait(1);
    CHECK(View.m_Title == 3 && View.m_Button == 0 && Menu.IsListening());
    Press(&MenuInput::m_KeyDecide);
    CHECK(View.m_bHasList && !View.m_Button && View.m_Rows.size() == 2 && !Menu.IsListening());
    Wait(kFramesUntilList);
    CHECK(Menu.IsListening());

    // Nothing chosen: nothing to ask. Two fit into the bag; one more and it is none again, one less and it is the most.
    Press(&MenuInput::m_KeyDecide);
    CHECK(!View.m_Answer && View.m_LastSound == ShopSound::Refused);
    Press(&MenuInput::m_KeyRight);
    Press(&MenuInput::m_KeyRight);
    CHECK(View.m_Sum == 300 && View.m_LastSound == ShopSound::Count);
    Press(&MenuInput::m_KeyRight);
    CHECK(View.m_Sum == 0 && View.m_LastSound == ShopSound::Count);
    Press(&MenuInput::m_KeyLeft);
    CHECK(View.m_Sum == 300);

    // The arrows beside the count do the same for the pointer, and a click elsewhere does nothing.
    Press(&MenuInput::m_MouseLeft);
    CHECK(View.m_Sum == 300);
    View.m_Arrow = -1;
    Press(&MenuInput::m_MouseLeft);
    CHECK(View.m_Sum == 150);
    View.m_Arrow = 1;
    Press(&MenuInput::m_MouseLeft);
    CHECK(View.m_Sum == 300);
    View.m_Arrow = 0;

    // 500 more can be paid.
    Press(&MenuInput::m_KeyDown);
    Press(&MenuInput::m_KeyRight);
    CHECK(View.m_Marked == 1 && View.m_Sum == 800);

    // "No" changes nothing but the counts.
    Press(&MenuInput::m_KeyDecide);
    CHECK(View.m_Answer == 0);
    Press(&MenuInput::m_KeyRight);
    Press(&MenuInput::m_KeyDecide);
    CHECK(!View.m_Answer && View.m_Sum == 0 && Progress.GetData().m_Money == 1000 && Progress.GetItemCount(6) == 0);

    Press(&MenuInput::m_KeyRight);
    Press(&MenuInput::m_KeyDecide);
    Press(&MenuInput::m_KeyDecide);
    CHECK(Progress.GetData().m_Money == 500 && Progress.GetItemCount(6) == 1 && View.m_Rows.size() == 1);

    // What costs more than there is cannot be chosen.
    Progress.AddMoney(-400);
    Press(&MenuInput::m_KeyRight);
    CHECK(View.m_Sum == 0 && View.m_LastSound == ShopSound::Refused);

    // Selling, with the button beside it.
    Press(&MenuInput::m_KeyCancel);
    CHECK(!View.m_bHasList && View.m_Button == 0);
    Press(&MenuInput::m_KeyRight);
    Press(&MenuInput::m_KeyDecide);
    Wait(kFramesUntilList);
    Press(&MenuInput::m_KeyRight);
    Press(&MenuInput::m_KeyDown);
    Press(&MenuInput::m_KeyRight);
    CHECK(View.m_Sum == 45);
    Press(&MenuInput::m_KeyDecide);
    Press(&MenuInput::m_KeyDecide);
    CHECK(Progress.GetData().m_Money == 145 && Progress.GetItemCount(5) == 7 && Progress.GetItemCount(7) == 3);

    Press(&MenuInput::m_KeyCancel);
    Press(&MenuInput::m_KeyCancel);
    Wait(1);
    CHECK(Menu.IsDone() && !View.m_bIsShown);

    // Where weapons are made better there are two buttons, with a gap between them, and without the weapons' file nothing to do.
    Shop.m_Kind = ShopRegister::Kind::Weapons;
    Menu.Start(Shop);
    Wait(1);
    Press(&MenuInput::m_KeyRight);
    CHECK(View.m_bMakesWeapons && View.m_Button == 2);
    Press(&MenuInput::m_KeyRight);
    CHECK(View.m_Button == 0);
    Press(&MenuInput::m_KeyLeft);
    Press(&MenuInput::m_KeyLeft);
    Press(&MenuInput::m_KeyDecide);
    CHECK(View.m_bHasList && View.m_Rows.empty());

    for (const ItemRecord& Record : kRecords)
    {
        Progress.SetItemCount(Record.m_Number, 0);
    }

    CItemDatabase::GetInstance().Clear();
}

/** @brief Where things are on the maps, and that a sign points on the picture where somebody goes in the world. */
static void TestAreaMaps(void)
{
    static constexpr float kNear = 0.001f;
    const auto IsNear = [](float A, float B) { return std::abs(A - B) < kNear; };

    CHECK(AreaMap::Get(AreaMap::kNone) == nullptr && AreaMap::Get(AreaMap::kCount) == nullptr);

    const AreaMap& Village = *AreaMap::Get(0);
    const tp::tanda::Vector2 Corner = Village.GetShare({ -140.0f, 5.0f, 140.0f });
    CHECK(IsNear(Corner.m_X, -0.5f) && IsNear(Corner.m_Y, 0.5f));

    // Two functions of the game, read one apart from the other: a step on the picture goes where the sign points.
    for (int32_t Number = 0; Number < AreaMap::kCount; ++Number)
    {
        const AreaMap& Map = *AreaMap::Get(Number);
        const float Width = std::abs(Map.m_OtherCorner[0] - Map.m_Corner[0]);
        const float Height = std::abs(Map.m_OtherCorner[1] - Map.m_Corner[1]);

        for (const auto& [X, Z] : { std::pair(1.0f, 0.0f), std::pair(0.0f, 1.0f), std::pair(-0.6f, 0.8f), std::pair(0.6f, -0.8f) })
        {
            const tp::tanda::Vector2 From = Map.GetShare({ 0.0f, 0.0f, 0.0f });
            const tp::tanda::Vector2 To = Map.GetShare({ X, 0.0f, Z });
            const float Turn = Map.GetTurn({ X, 0.0f, Z });

            CHECK(IsNear((To.m_X - From.m_X) * Width, -std::sin(Turn)) && IsNear((To.m_Y - From.m_Y) * Height, std::cos(Turn)));
        }
    }
}

/** @brief Some names on the maps come with the flags of the story, and some ways, too. */
static void TestMapSigns(void)
{
    static constexpr int32_t kLeft = 1;
    static constexpr int32_t kNorth = 37;
    static constexpr int32_t kForest = 30;
    static constexpr int32_t kPortsFlag = 685;
    static constexpr int32_t kForestFlag = 524;
    static constexpr int32_t kSecondWay = 2;

    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();

    const AreaMap& North = *AreaMap::Get(kNorth);
    const AreaMap& Forest = *AreaMap::Get(kForest);
    CHECK(map_signs::GetNames(North, kNorth, false, kLeft) == North.m_LeftNames);
    CHECK(map_signs::GetNames(Forest, kForest, false, kLeft)[1] == 0 && Forest.m_LeftNames[1] != 0);
    CHECK(!map_signs::IsWayKnown(kForest, false, kSecondWay) && map_signs::IsWayKnown(kForest, false, 1));
    CHECK(map_signs::IsWayKnown(kForest, true, kSecondWay) && map_signs::GetClient() < 0);

    // The two sets of flags are not mixed up.
    Progress.SetFlag(GameProgress::Set::Game, kForestFlag, true);
    CHECK(!map_signs::IsWayKnown(kForest, false, kSecondWay));
    Progress.SetFlag(GameProgress::Set::Snow, kForestFlag, true);
    CHECK(map_signs::IsWayKnown(kForest, false, kSecondWay));
    CHECK(map_signs::GetNames(Forest, kForest, false, kLeft) == Forest.m_LeftNames);

    Progress.SetFlag(GameProgress::Set::Game, kPortsFlag, true);
    const AreaMap::Names Later = map_signs::GetNames(North, kNorth, false, kLeft);
    CHECK(Later[0] != North.m_LeftNames[0] && Later[0] != 0 && Later[1] == North.m_LeftNames[1]);
    Progress.StartNewGame();

    // Every kind of shop has a picture of its own.
    std::bitset<map_signs::kShops + 1> Pictures;

    for (size_t Kind = 0; Kind < map_signs::kShops; ++Kind)
    {
        Pictures.set(static_cast<size_t>(map_signs::GetPicture(static_cast<map_signs::Shop>(Kind))));
    }

    CHECK(Pictures.count() == map_signs::kShops && !Pictures.test(0));
}

/** @brief A picture that is cut by a mask keeps its points where they were. */
static void TestMask(void)
{
    using Renderer = tp::fwk::tanda::RenderProcessDefault;

    static constexpr float kNear = 0.0001f;
    std::vector<Renderer::Vertex> Picture(4);
    const float Around[4][2] = { { 0.0f, 0.0f }, { 10.0f, 0.0f }, { 10.0f, 20.0f }, { 0.0f, 20.0f } };

    for (size_t Index = 0; Index < Picture.size(); ++Index)
    {
        Picture[Index].m_Position[0] = Around[Index][0];
        Picture[Index].m_Position[1] = Around[Index][1];
        Picture[Index].m_TexCoord[0] = Around[Index][0] / 10.0f;
        Picture[Index].m_TexCoord[1] = Around[Index][1] / 20.0f;
    }

    const std::vector<tp::tanda::Vector2> Mask = { { 4.0f, -5.0f }, { 4.0f, 8.0f }, { 30.0f, 8.0f }, { 30.0f, -5.0f } };
    std::vector<tp::tanda::Vector2> Backwards(Mask.rbegin(), Mask.rend());

    for (const auto& One : { Mask, Backwards })
    {
        const std::vector<Renderer::Vertex> Left = Renderer::Cut(Picture, One);
        CHECK(Left.size() == 4);

        for (const Renderer::Vertex& Corner : Left)
        {
            CHECK(Corner.m_Position[0] >= 4.0f && Corner.m_Position[0] <= 10.0f);
            CHECK(Corner.m_Position[1] >= 0.0f && Corner.m_Position[1] <= 8.0f);
            CHECK(std::abs(Corner.m_TexCoord[0] - Corner.m_Position[0] / 10.0f) < kNear);
            CHECK(std::abs(Corner.m_TexCoord[1] - Corner.m_Position[1] / 20.0f) < kNear);
        }
    }

    CHECK(Renderer::Cut(Picture, { { 40.0f, 0.0f }, { 50.0f, 0.0f }, { 50.0f, 9.0f } }).empty());
}

/** @brief The home menu: a direction opens what is there, if it may be opened. */
static void TestHome(void)
{
    using Home = SystemHomeRootSequence;

    MenuInput None;
    None.m_bIsActive = true;
    MenuInput Up = None;
    Up.m_PadUp = BUTTON_PRESSED;
    MenuInput Down = None;
    Down.m_KeyBack = BUTTON_PRESSED;
    MenuInput Back = None;
    Back.m_KeyCancel = BUTTON_PRESSED;
    MenuInput Click = None;
    Click.m_MouseLeft = BUTTON_PRESSED;
    Click.m_MouseX = 0.7f;

    // Without the book there are things and weapons, with it magic and the book; without a thing that can be used that button is dark.
    const Home::Offers Early = Home::MakeOffers(false, false);
    CHECK(Early[0].m_Entry == HomeEntry::Items && !Early[0].m_bCanUse && Early[3].m_Entry == HomeEntry::Weapons && Early[3].m_bCanUse);
    CHECK(Home::MakeOffers(false, true)[0].m_bCanUse && Home::MakeOffers(true, false)[3].m_Entry == HomeEntry::Book);
    UIManager::GetInstance().SetAllowed(UIManager::Switch::Book, false);
    CHECK(!Home::MakeOffers(true, false)[3].m_bCanUse && Home::MakeOffers(true, false)[0].m_Entry == HomeEntry::Magic);
    UIManager::GetInstance().SetAllowed(UIManager::Switch::Book, true);

    FakeHome View;
    Home Menu(View);
    Menu.Start(Early);
    CHECK(View.m_Looks[0] == HomeLook::Refused && View.m_Looks[3] == HomeLook::Normal && !Menu.IsListening());
    Menu.Update(None);
    Menu.Update(Up);
    CHECK(Menu.IsListening() && View.m_LastSound == HomeSound::Refused && !Menu.GetChoice());
    Menu.Update(Down);
    Menu.Update(None);
    CHECK(Menu.IsBehind() && View.m_LastSound == HomeSound::Choose && Menu.GetChoice() == HomeEntry::Weapons);

    // Behind the list it is the background, and closes when that is over.
    Menu.Update(Up);
    CHECK(Menu.IsBehind() && !Menu.IsDone() && View.m_bIsShown && !View.m_bHasPage);
    Menu.GoOn();
    Menu.Update(None);
    CHECK(Menu.IsDone() && !View.m_bIsShown);

    Menu.Start(Early);
    Menu.Update(None);
    Menu.Update(Back);
    Menu.Update(None);
    CHECK(Menu.IsDone() && !Menu.GetChoice() && View.m_LastSound == HomeSound::Close);

    Menu.Start(Early);
    Menu.Update(None);
    Menu.Update(Click);
    Menu.Update(None);
    CHECK(View.m_Inner == HomeEntry::Orders && Menu.IsListening() && !Menu.GetChoice() && View.m_bHasPage);

    // Orders and magic are pages of the menu itself: back from them it is there again, and an order closes it.
    View.m_InnerResult = HomePageResult::Back;
    Menu.Update(None);
    Menu.Update(None);
    CHECK(Menu.IsListening() && View.m_Looks[2] == HomeLook::Normal);
    Menu.Update(Click);
    View.m_InnerResult = HomePageResult::Closes;
    Menu.Update(None);
    Menu.Update(None);
    CHECK(Menu.IsDone() && !Menu.GetChoice() && View.m_LastSound == HomeSound::Close);
    View.m_InnerResult = HomePageResult::Stays;

    // On the way to ending E there are pages about playing, and things below.
    const Home::Offers Late = Home::MakeOffers(false, true, true);
    CHECK(Late[0].m_Entry == HomeEntry::Magic && Late[2].m_Entry == HomeEntry::Tutorials && Late[3].m_Entry == HomeEntry::Items);

    // Behind the options it waits as well, but it is there again after them.
    MenuInput Left;
    Left.m_bIsActive = true;
    Left.m_KeyLeft = BUTTON_PRESSED;
    Menu.Start(Early);
    Menu.Update(None);
    Menu.Update(Left);
    CHECK(Menu.IsBehind() && Menu.GetChoice() == HomeEntry::Options && View.m_bIsShown && !View.m_bHasPage);
    Menu.Return();
    Menu.Update(None);
    CHECK(Menu.IsListening() && !Menu.GetChoice() && View.m_bHasPage && View.m_Looks[1] == HomeLook::Normal);
}

/** @brief A list that is there and gone at once; the thing with the number 9 does nothing. */
class FakeList final : public SystemShortView
{
public:
    void Open(void) override { m_bIsShown = true; }
    void Close(void) override { m_bIsShown = false; }
    bool IsOpened(void) const override { return m_bIsShown; }
    bool IsGone(void) const override { return !m_bIsShown; }
    void ShowRows(std::span<const QuickRow>, int32_t First) override { m_First = First; }
    void ShowCursor(int32_t Place, const QuickRow& Row) override { m_Shown = { Place, Row.m_Number }; }
    int32_t FindPlaceAt(float X, float) const override { return X > 0.5f ? 4 : -1; }
    void PlaySe(QuickSound) override {}

    bool Take(const QuickRow& Row) override
    {
        m_Taken = Row.m_Number != 9 ? Row.m_Number : m_Taken;

        return Row.m_Number != 9;
    }

    bool m_bIsShown = false;
    int32_t m_First = -1;
    std::pair<int32_t, int32_t> m_Shown = { -1, -1 }; // the place and the number
    int32_t m_Taken = -1;
};

/** @brief The home menu opens by itself when another window becomes the active one, if it may and the player could open it too. */
static void TestHomeWithoutFocus(void)
{
    using Menu = UIManager::Menu;

    static SystemHomeScreen s_Home(InputManager::GetInstance()); // it is never drawn: the tasks do not run here
    UIManager& Menus = UIManager::GetInstance();
    GameMenus& Game = GameMenus::GetInstance();
    const auto Leave = [&Game](void)
    {
        Game.UpdateHome({}, true, 0.0f);
        Game.UpdateHome({}, false, 0.0f);
    };

    Menus.Register(Menu::Home, s_Home);
    Game.SetOpensWithoutFocus(true);

    // A window that never was the active one has lost nothing.
    Game.UpdateHome({}, false, 0.0f);
    Game.UpdateHome({}, false, 0.0f);
    CHECK(!Menus.IsOpen(Menu::Home));

    CHECK(!Game.IsPlayersMenuOpen());
    Leave();
    CHECK(Menus.IsOpen(Menu::Home) && Game.IsPlayersMenuOpen());

    // Once for each time.
    Menus.Close(Menu::Home);
    Game.UpdateHome({}, false, 0.0f);
    CHECK(!Menus.IsOpen(Menu::Home));

    // Not while the player must not open it.
    Menus.SetAllowed(UIManager::Switch::All, false);
    Leave();
    CHECK(!Menus.IsOpen(Menu::Home));
    Menus.SetAllowed(UIManager::Switch::All, true);

    Game.SetOpensWithoutFocus(false);
    Leave();
    CHECK(!Menus.IsOpen(Menu::Home));

    // The large map holds the game too; a pause that a script has made does not count as a menu.
    static LargeMapScreen s_Map(InputManager::GetInstance());
    Menus.Register(Menu::LargeMap, s_Map);
    CHECK(!Game.IsPlayersMenuOpen());
    MenuInput Map;
    Map.m_bIsActive = true;
    Map.m_Map = BUTTON_PRESSED;
    Game.UpdateLargeMap(Map);
    CHECK(Menus.IsOpen(Menu::LargeMap) && Game.IsPlayersMenuOpen());
    Menus.Close(Menu::LargeMap);

    CScriptMan::GetInstance().SetPause(CScriptMan::Pause_Actors | CScriptMan::Pause_Fight);
    CHECK(!Game.IsPlayersMenuOpen());
    CScriptMan::GetInstance().SetPause(0);

    // The button opens it when it is let go. Who holds it for a second gets the magic on the buttons, but only with the book.
    static QuickMagicScreen s_Magic(InputManager::GetInstance());
    static constexpr float kShort = 0.1f;
    static constexpr float kLong = 1.0f;

    Menus.Register(Menu::QuickMagic, s_Magic);
    MenuInput Pressed;
    Pressed.m_bIsActive = true;
    Pressed.m_Menu = BUTTON_PRESSED | BUTTON_HELD;
    MenuInput Holding = Pressed;
    Holding.m_Menu = BUTTON_HELD;
    MenuInput Released = Pressed;
    Released.m_Menu = BUTTON_RELEASED;
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();

    Game.UpdateHome(Pressed, true, kShort);
    CHECK(!Menus.IsAnyOpen());
    Game.UpdateHome(Released, true, kShort);
    CHECK(Menus.IsOpen(Menu::Home));
    Menus.Close(Menu::Home);

    Game.UpdateHome(Pressed, true, kShort);
    Game.UpdateHome(Holding, true, kLong);
    Game.UpdateHome(Released, true, kShort);
    CHECK(!Menus.IsAnyOpen());

    Progress.GetData().m_bHasWhiteBook = 1;
    Game.UpdateHome(Holding, true, kLong); // it was not pressed here
    CHECK(!Menus.IsAnyOpen());
    Game.UpdateHome(Pressed, true, kShort);
    Game.UpdateHome(Holding, true, kLong);
    CHECK(Menus.IsOpen(Menu::QuickMagic) && !Menus.IsOpen(Menu::Home) && Game.IsPlayersMenuOpen());
    Menus.Close(Menu::QuickMagic);

    // The four quick lists have buttons of their own; without a weapon of the kind nothing opens.
    static SystemShortScreen s_Quick(InputManager::GetInstance());
    Menus.Register(Menu::Quick, s_Quick);
    MenuInput Things;
    Things.m_bIsActive = true;
    Things.m_QuickLists[0] = BUTTON_PRESSED | BUTTON_HELD;
    Game.UpdateHome(Things, true, kShort);
    CHECK(Menus.IsOpen(Menu::Quick) && !Menus.IsOpen(Menu::Home));
    Menus.Close(Menu::Quick);
    MenuInput Spears = Things;
    Spears.m_QuickLists = { 0, 0, 0, BUTTON_PRESSED | BUTTON_HELD };
    Game.UpdateHome(Spears, true, kShort);
    Spears.m_QuickLists[3] = BUTTON_RELEASED;
    Game.UpdateHome(Spears, true, kShort);
    CHECK(!Menus.IsAnyOpen());
    Progress.StartNewGame();
}

/** @brief The quick menu: twelve rows, of which ten are seen. */
static void TestQuickMenu(void)
{
    MenuInput None;
    None.m_bIsActive = true;
    MenuInput Down = None;
    Down.m_PadDown = BUTTON_PRESSED | BUTTON_HELD;
    MenuInput Held = None;
    Held.m_PadDown = BUTTON_HELD;
    MenuInput Up = None;
    Up.m_KeyUp = BUTTON_PRESSED;
    MenuInput Decide = None;
    Decide.m_KeyDecide = BUTTON_PRESSED;

    std::vector<QuickRow> Rows;

    for (int32_t Row = 0; Row < 12; ++Row)
    {
        Rows.push_back({ Row, Row == 8 });
    }

    FakeList View;
    SystemShortRootSequence Menu(View);
    Menu.Start(Rows);
    CHECK(View.m_Shown == std::pair(8, 8) && View.m_First == 0 && !Menu.IsListening());
    Menu.Update(None, kFrame);
    Menu.Update(Down, kFrame);
    CHECK(Menu.IsListening() && View.m_Shown == std::pair(9, 9) && View.m_First == 0);

    // What does nothing is refused, and the list stays.
    Menu.Update(Decide, kFrame);
    CHECK(View.m_Taken == -1 && Menu.IsListening());

    // It goes on where the ten end, and from the last one to the first.
    Menu.Update(Down, kFrame);
    CHECK(View.m_Shown == std::pair(9, 10) && View.m_First == 1);
    Menu.Update(Down, kFrame);
    Menu.Update(Down, kFrame);
    CHECK(View.m_Shown == std::pair(0, 0) && View.m_First == 0);
    Menu.Update(Up, kFrame);
    CHECK(View.m_Shown == std::pair(9, 11) && View.m_First == 2);

    // A button that is held steps again, but not at once.
    Menu.Update(Down, kFrame);
    Menu.Update(Held, kFrame);
    CHECK(Menu.GetCursor() == 0);

    for (int32_t Frame = 0; Frame < 64; ++Frame)
    {
        Menu.Update(Held, kFrame);
    }

    CHECK(Menu.GetCursor() > 4 && Menu.GetCursor() < 10);

    // The pointer takes the row under it, and a click uses it.
    MenuInput Click = None;
    Click.m_bHasMouseMoved = true;
    Click.m_MouseX = 0.7f;
    Click.m_MouseLeft = BUTTON_PRESSED;
    Menu.Update(Click, kFrame);
    Menu.Update(None, kFrame);
    CHECK(View.m_Taken == View.m_First + 4 && Menu.IsDone());

    // Without a row it only says so, until the player goes back.
    MenuInput Back = None;
    Back.m_KeyCancel = BUTTON_PRESSED;
    Menu.Start({});
    Menu.Update(None, kFrame);
    Menu.Update(Down, kFrame);
    CHECK(Menu.IsListening());
    Menu.Update(Back, kFrame);
    Menu.Update(None, kFrame);
    CHECK(Menu.IsDone());

    // The key that has opened it closes it again.
    MenuInput Own = None;
    Own.m_QuickLists[1] = BUTTON_PRESSED;
    Menu.SetOwnButton(1);
    Menu.Start({});
    Menu.Update(None, kFrame);
    Menu.Update(Own, kFrame);
    Menu.Update(None, kFrame);
    CHECK(Menu.IsDone());
    Menu.SetOwnButton(std::nullopt);

    static_assert(snow::GetWeightClass(snow::WeaponKind::Sword, 25) == 5 && snow::GetWeightClass(snow::WeaponKind::Sword, 36) == 0);
    static_assert(snow::GetWeightClass(snow::WeaponKind::LargeSword, 26) == 3 && snow::GetWeightClass(snow::WeaponKind::Spear, 99) == 1);

    // The game stands still until the last menu lets go.
    CScriptMan& Scripts = CScriptMan::GetInstance();
    const uint32_t Before = Scripts.GetPause();
    UIManager::GetInstance().HoldGame(true);
    UIManager::GetInstance().HoldGame(true);
    UIManager::GetInstance().HoldGame(false);
    CHECK((Scripts.GetPause() & 3) == 3);
    UIManager::GetInstance().HoldGame(false);
    CHECK(Scripts.GetPause() == Before);
}

/** @brief A file with two quests: number 1 wants a thing, number 0 is none. */
static void TestQuests(void)
{
    static constexpr int32_t kFlags[] = { 1001, 1002, 1003 };
    static constexpr int32_t kLostFlag = 1010;
    static constexpr int32_t kOfferFlag = 1020;
    static constexpr int16_t kNone = QuestStep::kNoItem;

    struct File
    {
        uint32_t m_Magic = 0x545351;
        int32_t m_Version = 20091006;
        uint32_t m_Records = 16;
        uint32_t m_Count = 2;
        QuestRecord m_Quests[2] = {};
        QuestStep m_Steps[3] = {};
    } Data;

    Data.m_Quests[0].m_IsThere = -1;
    Data.m_Quests[1].m_IsThere = 1;
    Data.m_Quests[1].m_TitleText = 7000000;
    Data.m_Quests[1].m_OfferFlag = kOfferFlag;
    Data.m_Quests[1].m_LostFlag = kLostFlag;
    Data.m_Quests[1].m_StepCount = 3;
    Data.m_Quests[1].m_StepsOffset = offsetof(File, m_Steps);
    Data.m_Steps[0] = { kFlags[0], 100, {}, { 5, 6, kNone, kNone }, { 2, 1, 0, 0 } };
    Data.m_Steps[1] = { kFlags[1], QuestStep::kNoText, {}, { kNone, kNone, kNone, kNone }, {} };
    Data.m_Steps[2] = { kFlags[2], 300, {}, { kNone, kNone, kNone, kNone }, {} };

    QuestTable& Quests = QuestTable::GetInstance();
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();
    const std::span<const uint8_t> Bytes(reinterpret_cast<const uint8_t*>(&Data), sizeof(Data));
    CHECK(!Quests.Load(Bytes.first(20)) && Quests.Load(Bytes) && Quests.GetEnd() == 2);
    CHECK(Quests.Find(0) == nullptr && Quests.Find(2) == nullptr && Quests.Find(1)->m_TitleText == 7000000);

    using State = QuestTable::State;
    const auto SetFlag = [&Progress](int32_t Flag, bool IsOn) { Progress.SetFlag(GameProgress::Set::Game, Flag, IsOn); };
    CHECK(Quests.GetState(0) == State::NotBegun && Quests.GetState(1) == State::NotBegun && Quests.GetDoneShare() == 0);

    // Somebody has it to give from its flag on, but nobody is sent there twice, and not for one that goes on already.
    CHECK(!Quests.IsOffered(1));
    SetFlag(kOfferFlag, true);
    CHECK(Quests.IsOffered(1) && !Quests.IsOffered(0) && Quests.CountOffered() == 1);
    Progress.GetData().m_MediatedQuest = 1;
    CHECK(!Quests.IsOffered(1));
    Progress.GetData().m_MediatedQuest = -1;

    CHECK(!Quests.Begin(0) && !Quests.Begin(2) && Quests.Begin(1) && Progress.IsFlagOn(GameProgress::Set::Game, kFlags[0]));
    CHECK(Quests.GetState(1) == State::Running && !Quests.IsOffered(1) && Quests.CountOffered() == 0);
    std::vector<QuestTable::Step> Steps = Quests.GetSteps(1);
    CHECK(Steps.size() == 3 && Steps[0].m_Needs.size() == 2 && Steps[0].m_Needs[0].m_Item == 5 && Steps[0].m_Needs[0].m_Count == 2);
    CHECK(Steps[1].m_Needs.empty() && QuestTable::FindLastStep(Steps) == std::optional<size_t>(0));

    SetFlag(kLostFlag, true);
    CHECK(Quests.GetState(1) == State::Lost);
    SetFlag(kFlags[2], true); // who has done it cannot lose it any more
    CHECK(Quests.GetState(1) == State::Done && QuestTable::FindLastStep(Quests.GetSteps(1)) == std::optional<size_t>(2));
    CHECK(Quests.GetDoneShare() == 100);

    // Steps that leave the file are none.
    Data.m_Quests[1].m_StepsOffset = sizeof(Data) - 4;
    CHECK(Quests.GetSteps(1).empty() && Quests.GetState(1) == State::NotBegun);
    Quests.Clear();
    Progress.StartNewGame();
}

/** @brief Three words in a file, and what they can do. */
static void TestWords(void)
{
    using Effect = WordRecord::Effect;

    struct File
    {
        uint32_t m_Magic = 0x794B504B;
        int32_t m_Count = 2;
        int32_t m_Unknown = 0;
        uint32_t m_Targets = 0;
        uint32_t m_WordsOffset = 20;
        uint32_t m_PartMagic = 0x00444557;
        int32_t m_Version = 20090707;
        int32_t m_WordCount = 4;
        int32_t m_Unknown2 = 0;
        WordRecord m_Words[4] = {};
    } Data;

    Data.m_Words[0] = { 0, WordRecord::Place_Before, Effect::Attack, { 2 }, 0 };
    Data.m_Words[1] = { 1, WordRecord::Place_Before, Effect::Attack, { 4 }, 0 };
    Data.m_Words[2] = { 40, WordRecord::Place_Before, Effect::GuardBreak, { 0, 0, 0, 0, 4 }, 0 };
    Data.m_Words[3] = { 64, WordRecord::Place_Behind, Effect::MagicCost, { 0, 0, 2 }, 0 };

    WordDatabase& Words = WordDatabase::GetInstance();
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();
    const std::span<const uint8_t> Bytes(reinterpret_cast<const uint8_t*>(&Data), sizeof(Data));
    CHECK(!Words.Load(Bytes.first(60)) && Words.Load(Bytes) && Words.GetWords().size() == 4);
    CHECK(Words.Find(40)->GetValue() == 4 && Words.Find(41) == nullptr && WordDatabase::GetNameText(64) == 8006400);

    const WordTarget Sword = { WordTarget::Kind_Weapon, 0, 10 };
    const WordTarget Blast = { WordTarget::Kind_Magic, 3, 2 };
    const WordTarget Phantasm = { WordTarget::Kind_Magic, 9, 8 };
    CHECK(WordDatabase::IsUseful(Data.m_Words[0], Sword) && !WordDatabase::IsUseful(Data.m_Words[0], Blast));
    CHECK(WordDatabase::IsUseful(Data.m_Words[3], Blast) && WordDatabase::IsUseful(Data.m_Words[3], Phantasm));
    CHECK(!WordDatabase::IsUseful({ 0, 1, Effect::Magic, {}, 0 }, Phantasm) && WordDatabase::IsUseful({ 0, 1, Effect::Magic, {}, 0 }, Blast));

    // Nothing is known at first; of two that are as strong as each other the rank of the effect decides.
    CHECK(Words.FindBest(Sword, WordRecord::Place_Before) == WordDatabase::kNone && Words.GetKnownShare() == 0);
    Progress.GetData().m_Words[0] = (1ull << 0) | (1ull << 40);
    CHECK(Words.FindBest(Sword, WordRecord::Place_Before) == 40 && Words.GetKnownShare() == 50);
    Progress.GetData().m_Words[0] |= 1ull << 1;
    CHECK(Words.FindBest(Sword, WordRecord::Place_Before) == 1);

    CHECK(WordDatabase::Get(Sword, WordRecord::Place_Before) == WordDatabase::kNone);
    Words.Set(Sword, WordRecord::Place_Before, 1);
    Words.Set(Blast, WordRecord::Place_Behind, 64);
    Words.Set(Blast, WordRecord::Place_Before, 99); // there is none
    CHECK(Progress.GetData().m_WordsBefore[10] == 1 && Progress.GetData().m_WordsBehind[2] == 64 && Progress.GetData().m_WordsBefore[2] == -1);

    // Magics and arts by their number; the arts are the first two.
    Progress.SetMagic(1, true);
    Progress.SetMagic(3, true);
    const std::vector<WordTarget> Targets = WordDatabase::FindTargets(WordTarget::Kind_All);
    CHECK(Targets.size() == 2 && Targets[0].m_Kind == WordTarget::Kind_Magic && Targets[0].m_Place == 2);
    CHECK(Targets[1].m_Kind == WordTarget::Kind_Art && Targets[1].m_Place == 0 && WordDatabase::GetNameText(Targets[1]) == 5000100);
    Words.Clear();
    Progress.StartNewGame();
}

/** @brief Which magic can lie on which button, and how one goes from button to button. */
static void TestMagicPage(void)
{
    MenuInput Up;
    Up.m_bIsActive = true;
    Up.m_PadUp = BUTTON_PRESSED;
    MenuInput Right;
    Right.m_bIsActive = true;
    Right.m_KeyRight = BUTTON_PRESSED;
    CHECK(HomeMagicPage::FindNext(0, Up) == 2 && HomeMagicPage::FindNext(3, Up) == 3 && HomeMagicPage::FindNext(2, Right) == 3);
    CHECK(HomeMagicPage::FindNext(1, {}) == 1);

    // The layouts for one hand: 1 to 3 have only the buttons on the left, 4 to 6 those on the right.
    CHECK(HomeMagicPage::CanChange(0, 0) && HomeMagicPage::CanChange(1, 7) && !HomeMagicPage::CanChange(1, 2));
    CHECK(HomeMagicPage::CanChange(2, 3) && !HomeMagicPage::CanChange(2, 4) && HomeMagicPage::CanChange(3, 6));

    // Guard and dodge are there from the start; magic needs the book.
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();
    Progress.SetMagic(1, true);
    Progress.SetMagic(2, true);
    Progress.SetMagic(5, true);
    CHECK(HomeMagic::FindAll() == std::vector<int32_t>({ 1, 2, 0 }));
    Progress.GetData().m_bHasWhiteBook = 1;
    CHECK(HomeMagic::FindAll() == std::vector<int32_t>({ 1, 2, 5, 0 }));
    CHECK(HomeMagic::Get(5).m_NameText == 5000500 && HomeMagic::Get(99).m_Number == 0);
    Progress.StartNewGame();
}

/** @brief The rules of the book that need no picture. */
static void TestBook(void)
{
    // A list goes on as little as possible, and never beyond its end.
    CHECK(BookList::FindFirst(0, 5, 6, 10) == 0 && BookList::FindFirst(0, 6, 6, 10) == 1 && BookList::FindFirst(4, 2, 6, 10) == 2);
    CHECK(BookList::FindFirst(4, 9, 6, 10) == 4 && BookList::FindFirst(3, 0, 6, 4) == 0 && BookList::FindFirst(9, 3, 6, 5) == 0);

    using Tab = WhiteBookScreen::Tab;
    CHECK(WhiteBookScreen::FindNext(Tab::Notes, 1, false) == Tab::Maps && WhiteBookScreen::FindNext(Tab::Notes, 1, true) == Tab::Fragments);
    CHECK(WhiteBookScreen::FindNext(Tab::Maps, -1, false) == Tab::Notes && WhiteBookScreen::FindNext(Tab::Maps, -1, true) == Tab::Fragments);

    // Everything is new in a new game until the player has looked at it.
    using News = GameProgress::News;
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();
    CHECK(Progress.IsNew(News::Item, 767) && !Progress.IsNew(News::Item, 768) && Progress.IsNew(News::Weapon, 63));
    Progress.SetNew(News::Item, 70, false);
    Progress.SetNew(News::Story, 4 * 50 + 3, false);
    CHECK(!Progress.IsNew(News::Item, 70) && Progress.IsNew(News::Item, 71) && !Progress.IsNew(News::Story, 203));
    CHECK(Progress.GetData().m_NewItems[1] == ~(1ull << 6) && !Progress.HasFragment() && Progress.GetData().m_NewFragments == 0x1F);
    Progress.GetData().m_Fragments[2] = 0;
    CHECK(Progress.HasFragment() && !Progress.IsSecondHalf());
    Progress.StartNewGame();

    // The book has its own pictures of the same places.
    const AreaMap* const pSmall = AreaMap::Get(0);
    const AreaMap* const pBook = AreaMap::GetInBook(0);
    CHECK(pSmall->m_PictureHash != pBook->m_PictureHash && pSmall->m_Item == pBook->m_Item && AreaMap::GetInBook(AreaMap::kCount) == nullptr);
    CHECK(pBook->GetShare({ 14.0f, 0.0f, -28.0f }).m_X == pSmall->GetShare({ 14.0f, 0.0f, -28.0f }).m_X);
}

int main(void)
{
    TestTexts();
    TestTime();
    TestVoice();
    TestPages();
    TestOrder();
    TestClose();
    TestTags();
    TestCommands();
    TestTalkPages();
    TestTalk();
    TestCaptions();
    TestGauge();
    TestMagicGaugeMarks();
    TestTutorials();
    TestShops();
    TestItems();
    TestMenus();
    TestHome();
    TestQuickMenu();
    TestShop();
    TestAreaMaps();
    TestMapSigns();
    TestQuests();
    TestWords();
    TestBook();
    TestMagicPage();
    TestMask();
    TestHomeWithoutFocus(); // the last one: it leaves its menu registered
    TestSigns();
    TestView();

    printf("talk_tests: %d failures\n", s_Failures);

    return s_Failures;
}
