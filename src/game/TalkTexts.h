#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "game/TextLanguage.h"
#include "libtp/res/ResourcePack.h"

/** @brief One sentence of a talk. docs/formats/messages.md, section 2. In retail 64 bytes, whose accessors begin at 0x1400D48B0. */
struct TalkSentence
{
    /** @brief What the two who talk do when it comes. 0x1404E38E0 (read). */
    enum class Turn : int32_t
    {
        No = -1,
        ToEachOther = 0,
        Back = 2, // from each other again; what 1 does was not read
    };

    static constexpr int32_t kNobody = 0;

    std::string m_Voice; // the line's name, without "ra_"
    std::string m_StartCalls;
    std::string m_EndCalls;
    Turn m_Turn = Turn::No;
    int32_t m_Listener = kNobody; // numbers of actors
    int32_t m_Speaker = kNobody;
    bool m_bIsLeftOut = false;
    int32_t m_Talker = -1; // in talker_name.tnd
    std::string m_Text;
};

/** @brief All that belongs to one number. */
struct TalkRecord
{
    static constexpr int32_t kNone = -1;

    /** @brief How it goes on (+0x1C). The numbers are retail's, the names ours. */
    enum class Kind : int32_t
    {
        ByButton = 0,   // after each page the player presses a button
        Added = 1,      // the same, but new sentences come below the old ones as long as there is room
        ByText = 2,     // by itself, as soon as the text is there
        ByVoice = 3,    // as 0, but also when the voice is over
    };

    /** @brief What 0x1404DFAC0 answers for a talk (+0x20): from how far away somebody can be spoken to. */
    enum class Reach : int32_t
    {
        None = 0, // there is no such talk
        Near = 1,
        Far = 2,
        Other = 3, // 94 talks have it; what it means was not read
    };

    int32_t m_Number = kNone;
    int32_t m_Next = kNone; // goes on by itself with this one
    Kind m_Kind = Kind::ByButton;
    Reach m_Reach = Reach::Near;
    bool m_bIsStaged = false; // +0x24: 1 in 59 talks, which changes a flag at the start (0x1404E3130); for what was not read
    std::vector<TalkSentence> m_Sentences;
};

/** @brief The texts of the talks, by number: the PACK snow/text/talk_all has several files a language. 0x1400D25B0 (read in part). */
class TalkTexts
{
public:
    static constexpr const char* kPackName = "snow/text/talk_all";

    /** @brief Adds a file: talk_A, talk_EX. Numbers that are there already are replaced. */
    bool Load(const tp::res::ResourcePack& Pack, const char* Name, TextLanguage Language);

    /** @brief The same for the text of one; false when it has no number. */
    bool Read(std::string_view Rows);
    void Clear(void) noexcept { m_Records.clear(); }

    /** @brief Puts one there that is in no file. */
    void Put(const TalkRecord& Record) { m_Records[Record.m_Number] = Record; }

    /** @brief Null for a number that is not there. */
    const TalkRecord* Find(int32_t Number) const noexcept;
    size_t GetCount(void) const noexcept { return m_Records.size(); }

private:
    std::map<int32_t, TalkRecord> m_Records;
};
