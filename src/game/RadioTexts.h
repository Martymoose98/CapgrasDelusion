#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "game/TextLanguage.h"
#include "libtp/res/ResourcePack.h"

/** @brief One sentence of the radio. docs/formats/messages.md, section 2. In retail 56 bytes, whose accessors begin at 0x1400C80E0. */
struct RadioSentence
{
    bool m_bLastsAsVoice = false; // STREAM; else TIME
    int32_t m_Talker = -1;        // in talker_name.tnd
    float m_Seconds = 0.0f;       // behind the voice, or in all
    std::string m_Voice;          // the line's name, without "ra_"
    std::string m_StartCalls;
    std::string m_EndCalls;
    std::string m_Text;
    bool m_bIsLeftOut = false;
};

/** @brief All that belongs to one number. */
struct RadioRecord
{
    static constexpr int32_t kNone = -1;
    static constexpr int32_t kMostImportant = 4; // waits for its turn and is never lost

    int32_t m_Number = kNone;
    int32_t m_Next = kNone; // goes on by itself with this one
    int32_t m_Importance = 0;
    std::vector<RadioSentence> m_Sentences;
};

/** @brief The texts of the radio, by number: the PACK snow/text/radio_all has several files for each language. 0x1400C5E60 (read). */
class RadioTexts
{
public:
    static constexpr const char* kPackName = "snow/text/radio_all";

    /** @brief Adds a file: radio_A, radio_EX. Numbers that are there already are replaced. */
    bool Load(const tp::res::ResourcePack& Pack, const char* Name, TextLanguage Language);

    /** @brief The same for the text of one; false when it has no number. */
    bool Read(std::string_view Rows);
    void Clear(void) noexcept { m_Records.clear(); }

    /** @brief Null for a number that is not there. */
    const RadioRecord* Find(int32_t Number) const noexcept;
    size_t GetCount(void) const noexcept { return m_Records.size(); }

private:
    std::map<int32_t, RadioRecord> m_Records;
};
