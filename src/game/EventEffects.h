#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "game/CActorModelBase.h"
#include "game/EventSceneText.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief An effect in the lists of a scene: EventCutEffect. Its places in the file are from 552 of them, compared with the XML beside each
 * list (measured).
 */
struct EventCutEffect
{
    static constexpr uint32_t kType = 216;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Name; // empty for one that has a number
    int32_t m_Number;
    int32_t m_Unread0C;
    int32_t m_StartFrame;
    int32_t m_EndFrame;
    tp::fnd::RelPtr<char> m_PathFile;
    int32_t m_PathOffset; // emt_offset_
    uint8_t m_bIsGlobal;
    uint8_t m_bIsSnow;    // snow_caluc_flag_
    uint8_t m_Padding22[2];
    float m_Scale[3];
    float m_Offset[3];
    float m_Rotation[3];  // degrees
};

static_assert(offsetof(EventCutEffect, m_Scale) == 36);
static_assert(sizeof(EventCutEffect) == 72);

/**
 * @brief The effects of a scene, by number or by name, and what moves them. A part of retail's 0x140397930 with the cases 29, 30 and 37 of
 * 0x140378370 (read); the name is ours.
 */
class EventEffects
{
public:
    /** @brief Those that stand in the text. */
    void Add(const EventBlock& Block, int32_t Cut);

    /** @brief One of a list. The cuts are numbered from 1 on; 0 is for the whole scene. */
    void Add(const EventCutEffect& Source, int32_t Cut);

    /** @brief Asks for all animations that they need. Folder is the scene's own, with a / at its end. */
    void Load(const std::string& Folder);

    /** @brief Once the files are there. */
    void Open(void);

    /** @brief Finds the actor that an effect of a cut goes with, or null. */
    using ActorFinder = std::function<const CActorModelBase*(const EventEffect& Line, int32_t Cut)>;

    /** @brief Starts, moves and stops them. The times are the seconds since the scene and the cut began. */
    void Update(int32_t Cut, float SceneSeconds, float CutSeconds, const ActorFinder& FindActor);

    /** @brief Whatever belongs to a cut is gone with it, at once. In 0x14039D030 (read). */
    void EndCut(int32_t Cut) noexcept;
    void Clear(void) noexcept;

private:
    struct Entry
    {
        EventEffect m_Line;
        int32_t m_Cut = 0;
        tp::effect_lib::CEffectHandle m_Effect; // +0x90
    };

    struct Path
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        tp::effect_lib::CEmtPlayer m_Player;
    };

    void Move(Entry& Effect, float Seconds, const ActorFinder& FindActor);

    std::vector<Entry> m_Effects;
    std::map<std::string, Path> m_Paths; // by the name of the file, in small letters and without its ending
};
