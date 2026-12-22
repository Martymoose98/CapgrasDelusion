/**
 * @brief Checks of what is said over a map, without game files: the order of the radio, how long its lines stay, the tags of the texts.
 * Ours: the texts in here are written for the test. A failed check prints its line; the exit code is the number of failures.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/GameProgress.h"
#include "game/RadioPlayer.h"
#include "game/RadioTexts.h"
#include "game/RadioWindow.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptCommands.h"
#include "game/ScriptManager.h"
#include "game/TextTable.h"
#include "game/TextTags.h"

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
        if (m_bIsOpen)
        {
            m_Log += IsAtOnce ? "hide " : "close ";
        }

        m_bIsOpen = false;
    }

    bool IsWindowOpen(void) const override { return m_bIsOpen; }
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
}

static void TestTags(void)
{
    CHECK(ExpandTextTags("plain") == "plain");
    CHECK(ExpandTextTags("a <NIER> b") == "a NIER b");
    CHECK(ExpandTextTags("<FONT=ITALIC>word</FONT> end") == "word end");
    CHECK(ExpandTextTags("1 < 2") == "1 < 2");
    CHECK(ExpandTextTags("").empty());
    CHECK(CountCharacters("a\xC3\xA9\xE3\x81\x82") == 3);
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

    printf("talk_tests: %d failures\n", s_Failures);

    return s_Failures;
}
