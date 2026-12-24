#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "game/CAudioMan.h"
#include "game/EventActors.h"
#include "game/EventCurves.h"
#include "game/EventEffects.h"
#include "game/EventLights.h"
#include "game/EventSceneText.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/ResActionCommand.h"
#include "libtp/res/ResourcePack.h"

class CCamera;

/**
 * @brief Plays the scenes of the story: a timeline of cuts, each with its camera, whose clock is the scene's sound. The name is in a marker
 * of the program ("CEventMan::Execute"); the object is at 0x143782CA0. One scene at a time. Built: the cuts and their cameras, the clock,
 * light and picture, fades; docs/formats/event_scenes.md says what is not.
 */
class CEventMan
{
public:
    struct StartValues
    {
        float m_CameraBlendIn = 0.0f;  // seconds
        float m_CameraBlendOut = 0.0f; // +0x160168
        bool m_bShowsPicture = true;   // +0x271961: what still covers the picture at the end goes away
        bool m_bRestoresArea = true;   // +0x271962: the map gets its light back
    };

    static CEventMan& GetInstance(void);

    // Before a scene.

    /** @brief For tests, and ours: no scene is loaded, so that each is over as soon as it starts, and its sound is not heard. */
    void SetOff(void) noexcept { m_bIsOff = true; }
    bool IsOff(void) const noexcept { return m_bIsOff; }

    /** @brief Asks for the files of a scene, in place of those of the one before. 0x140395810 (read). */
    void Load(const char* pName);

    /** @brief True until all that a scene needs is there, or is known not to come. */
    bool IsLoading(void) const noexcept { return m_LoadStep == LoadStep::Text || m_LoadStep == LoadStep::Parts; }
    bool IsLoaded(void) const noexcept { return m_LoadStep == LoadStep::Done; } // +0x160161

    /** @brief What the scene is made of, with which the loading ends. A test brings its own. */
    void SetScene(EventSceneText Text, std::map<std::string, tp::effect_lib::CEmtCameraPlayer> Cameras);

    /** @brief The sound by which it goes; else it is "MA_" and the scene's name. 0x14039C0C0 (read). */
    void SetSoundName(const char* pName) { m_SoundName = pName; }

    // While it runs.

    /** @brief 0x14039C7A0 (read). False when there is no scene. */
    bool Start(const StartValues& Values);

    /** @brief Goes to the beginning of a cut. 0x14039C0E0 (read). Not for the first one, where a scene begins anyway. */
    void JumpTo(int32_t Cut);

    /**
     * @brief One frame, before anything else in the map moves. 0x140391A20 (read).
     * @return the seconds that pass for the rest of the game: while a scene runs, those of the scene
     */
    float Execute(float DeltaSeconds);

    bool IsRunning(void) const noexcept { return m_bIsRunning; }     // +0x160160
    bool HasBeenSkipped(void) const noexcept { return m_bIsSkipped; } // +0x160164

    // After it.

    /** @brief 0x14039D4B0 (read). */
    void Finish(bool IsSkipped);

    /**
     * @brief Lets go of the scene; the map's camera and light come back. 0x140396FA0 (read).
     * @param Frames so many later, and until then the last picture of the scene stays; 0 for at once
     */
    void Release(int32_t Frames);

    /** @brief Whether the picture is that of the scene, which stays until it is let go of. */
    bool HasCamera(void) const noexcept { return m_bIsRunning || m_FramesToRelease > 0; }

    const std::string& GetName(void) const noexcept { return m_Name; }
    int32_t GetCut(void) const noexcept { return m_Cut; }
    double GetSceneTime(void) const noexcept { return m_SceneTime; }

    /** @brief The clock of all shaders, in seconds, before each frame: some models of a scene begin theirs at a moment. */
    void SetShaderTime(float Seconds) noexcept { m_ShaderTime = Seconds; }

    // For a program in which one goes back and on in a scene. Ours: the game never does any of this.

    const EventSceneText& GetText(void) const noexcept { return m_Text; }

    /** @brief Whether anything is made of a command in the lists beside the text. */
    static bool IsCommandBuilt(uint32_t Type) noexcept;

    /**
     * @brief Goes to the beginning of a cut, as if all cuts before it had been and none behind it (EventPast). The sound ends, and until
     * RestartSound the scene goes by the frames, however many there are and however long.
     */
    void GoToCut(int32_t Cut);

    /** @brief The sound begins at the time of the scene, which goes by it again. */
    void RestartSound(void);

    /** @brief For who holds the game: the sound stands still too. */
    void SetSoundPaused(bool IsPaused) const;

private:
    enum class LoadStep
    {
        Nothing,
        Text,  // event_scrl
        Parts, // what its text names
        Done,
        Failed,
    };

    /** @brief The clock by the sound. +0x271968 to +0x271981; two switches there, for a pause and for a new start, are not built. */
    struct SoundClock
    {
        SoundHandle m_Sound;
        double m_Position = 0.0;   // +0x271970: as far as it has been counted
        bool m_bWasAsked = false;  // ours, for the log: which of the two clocks it was in the frame before
        bool m_bWasPlaying = false;
        bool m_bIsByFrames = false;  // ours, and
        bool m_bWasRestarted = false; // no other sound with that name counts
    };

    void ReleaseNow(void);
    void UpdateLoading(void);
    void LoadParts(void);
    void ReadLists(void);
    void ReadCommand(const tp::fwk::ActionCommand& Command, int32_t Cut);
    std::map<std::string, tp::effect_lib::CEmtCameraPlayer> FindCameras(void) const;

    /** @brief How far the scene goes in this frame, in seconds. */
    double GetStep(double DeltaSeconds);

    /** @brief What the first curve of this kind says at a frame of a block, or nothing. */
    std::optional<float> FindCurveValue(const EventBlock& Block, EventCurveLine::Kind What, float Frame) const;
    std::optional<float> GetCurveValue(const EventCurveLine& Line, float Frame) const;

    /** @brief Fades the picture out, and finishes the scene when that is done. True when it is over. */
    bool UpdateSkip(void);
    void NextCut(double TimeInCut);
    void SetCamera(const EventBlock& Cut);
    void BeginBlock(const EventBlock& Block);

    /** @brief Cuts are numbered from 1 on where things belong to them; 0 is the whole scene. */
    int32_t GetNumber(const EventBlock& Block) const noexcept { return &Block == &m_Text.m_Scene ? 0 : m_Cut + 1; }
    void EndBlock(const EventBlock& Block);

    /** @brief What lies between two times. 0x140397930 (read), as far as it is built. */
    void Run(const EventBlock& Block, float Now, float Before, bool IsFirst);
    void RunSwitches(const EventBlock& Block, float Now, float Before, bool IsFirst);
    void RestoreLampGroups(void) const;
    void KeepMapParts(void);
    void ApplyPicture(const EventPast& Past) const;

    std::string m_Name;      // +0x160170
    std::string m_SoundName; // +0x160190
    LoadStep m_LoadStep = LoadStep::Nothing;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_TextPack;                          // +0x299998
    std::map<std::string, tp::fnd::SharedHandle<tp::res::ResourcePack>> m_CameraPacks; // by the name in the text
    std::map<std::string, tp::fnd::SharedHandle<tp::res::ResourcePack>> m_CurvePacks;  // likewise
    EventCurves m_Curves; // of m_TextPack
    EventActors m_Actors;
    EventLights m_Lights;
    EventEffects m_Effects;
    std::set<uint32_t> m_UnbuiltCommands; // that the log has already
    std::map<std::string, tp::effect_lib::CEmtCameraPlayer> m_Cameras;
    EventSceneText m_Text;

    StartValues m_Values;
    SoundClock m_Clock;
    int32_t m_FramesToRelease = 0;    // +0x2718FC
    int32_t m_Cut = 0;                // +0x1605B0
    float m_ShaderTime = 0.0f;        // ours: retail asks the renderer
    double m_SceneTime = 0.0;         // +0x2718D0
    double m_TimeInCut = 0.0;         // +0x2718E0, not beyond its end
    double m_WholeTimeInCut = 0.0;    // +0x2718E8, beyond it
    CCamera* m_pCameraBefore = nullptr; // +0x2718F0, a number there: the map's own, which comes back after the scene
    uint32_t m_AreaBefore = 0;        // +0x2718F4
    uint32_t m_WindBefore = 0;        // +0x2718F8
    uint16_t m_LampGroupsBefore = 0;
    std::map<uint32_t, std::optional<bool>> m_MapPartsBefore; // of those that the scene switches
    bool m_bIsRunning = false;        // +0x160160
    bool m_bIsSkipped = false;        // +0x160164
    bool m_bIsOff = false;
};
