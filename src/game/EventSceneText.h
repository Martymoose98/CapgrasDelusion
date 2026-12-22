#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "libtp/math/KMath.h"

/** @brief A line of an event.scrl in its words: what it is about, and then its values. */
class EventSceneLine
{
public:
    /** @brief Words are parted by spaces, tabs, = , ( ) ; and quotes, several of them count as one. 0x140393260 (read). */
    explicit EventSceneLine(const std::string& Line);

    bool IsEmpty(void) const noexcept { return m_Words.empty(); }
    const std::string& GetKey(void) const noexcept { return m_Words.front(); }
    size_t GetCount(void) const noexcept { return m_Words.size() - 1; }

    /** @brief A value, or an empty text for one that is not there. */
    const char* GetText(size_t Index) const noexcept { return Index + 1 < m_Words.size() ? m_Words[Index + 1].c_str() : ""; }

    /** @brief 0x14039D770 (read). @param Default for one that is not there, or no number */
    float GetFloat(size_t Index, float Default = 0.0f) const noexcept;

    /** @brief 0x1400D5D80 (read): in tens, or in sixteens with 0x in front. */
    int32_t GetInt(size_t Index, int32_t Default = 0) const noexcept;

    /** @brief A time: frames in the file, seconds in the game. */
    float GetSeconds(size_t Index) const noexcept;

private:
    std::vector<std::string> m_Words;
};

/** @brief Where something stands that a scene moves: OFFSET, ROTATE and SCALE. */
struct EventPlace
{
    tp::K_MATH::CVector m_Offset; // +0x10
    tp::K_MATH::CVector m_Angles; // +0x20, radians
    tp::K_MATH::CVector m_Scale = { 1.0f, 1.0f, 1.0f }; // +0x30

    /** @brief Without the scale. 0x140393160 (read). */
    tp::K_MATH::CMatrix GetMatrix(void) const noexcept;
};

/** @brief The camera of a cut. */
struct EventCamera
{
    std::string m_File; // without its ending
    double m_Start = 0.0;  // seconds in the file, +0x48 of the cut
    double m_Length = 0.0; // +0x50
    EventPlace m_Place;    // +0xB0: all of it is moved by that
};

/** @brief Light and picture change to those of an area. 80 bytes in retail. */
struct EventAreaChange
{
    float m_Start = 0.0f;      // +0x40
    float m_Seconds = 0.0f;    // +0x44, that it takes
    uint32_t m_Number = 0;     // +0x48
    uint32_t m_WindNumber = 0; // +0x4C
};

/** @brief FADE_IN and FADE_OUT. */
struct EventFade
{
    int32_t m_Colour = 0;
    bool m_bShowsPicture = false;
    float m_Start = 0.0f;
    float m_End = 0.0f;
};

/** @brief What happens in a cut, or in the whole scene. 0x2D10 bytes in retail; the parts that are built. */
struct EventBlock
{
    EventCamera m_Camera;
    std::vector<EventAreaChange> m_Areas; // at most 64, +0x2280
    std::vector<EventFade> m_Fades;
    float m_NearClip = 0.0f;    // +0x80
    float m_EffectSpeed = 1.0f; // +0x90
    bool m_bIsLast = false;     // +0x84: END_CUT
    double m_Beginning = 0.0;   // +0x58: when it begins in the scene, in seconds
};

/** @brief The timeline of a scene. */
struct EventSceneText
{
    EventBlock m_Scene; // for all of it, with the times of the scene
    std::vector<EventBlock> m_Cuts;
    float m_Length = 0.0f; // all cuts together, in seconds
};

/** @brief Reads an event.scrl. 0x140394260 and 0x140380470 for the lines, 0x140378370 for what they become (read). */
EventSceneText ReadEventSceneText(std::span<const uint8_t> File);
