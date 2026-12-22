#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "game/TextLanguage.h"
#include "libtp/res/ResourcePack.h"

/** @brief A text that is there for a time. docs/formats/messages.md, section 2. In retail 1048 bytes (0x1400B9F50, read). */
struct CaptionSentence
{
    /** @brief Where it is written. The numbers are the files' (0x1400BA190, read). */
    enum class Place : int32_t
    {
        Black = 1,     // in the middle of a black picture
        Board = 2,     // below the picture, as the subtitles of a scene
        BlackLine = 3, // as 1, one line with a stroke below it
        White = 4,     // the same two over white
        WhiteLine = 5,
    };

    Place m_Place = Place::Black;
    float m_Starts[2] = {}; // seconds since the caption began; the first for the Japanese voices, the second for the English
    float m_Ends[2] = {};
    float m_FadeIn = 0.0f;
    float m_FadeOut = 0.0f; // behind the end
    bool m_bIsLeftOut = false;
    std::string m_Text;
};

/** @brief All that belongs to one number. */
struct CaptionRecord
{
    int32_t m_Number = 0;
    std::vector<CaptionSentence> m_Sentences;
};

/** @brief The captions that scripts ask for, by number: caption_script in snow/text/caption_all. 0x1400B8530 with 0x1400B8990 (read). */
class CaptionTexts
{
public:
    static constexpr const char* kPackName = "snow/text/caption_all";

    bool Load(const tp::res::ResourcePack& Pack, const char* Name, TextLanguage Language);
    bool Read(std::string_view Rows);
    void Clear(void) noexcept { m_Records.clear(); }

    /** @brief Null for a number that is not there. */
    const CaptionRecord* Find(int32_t Number) const noexcept;

    /** @brief The one with the lowest number, or null: the file of a scene has only that. 0x1400B82D0 (read). */
    const CaptionRecord* GetFirst(void) const noexcept { return m_Records.empty() ? nullptr : &m_Records.begin()->second; }

private:
    std::map<int32_t, CaptionRecord> m_Records;
};
