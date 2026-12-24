#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "TestWay.h"
#include "game/AppDecalManager.h"
#include "game/BackgroundScene.h"
#include "game/CActorModelBase.h"
#include "game/CEventMan.h"
#include "game/EffectMeshes.h"
#include "game/PlayerInput.h"
#include "game/SceneSurroundings.h"
#include "game/ScreenFade.h"
#include "game/StageEnvironment.h"
#include "game/StageEnvironmentManager.h"
#include "game/TextLanguage.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/fwk/GameLoopTask.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/SceneMesh.h"
#include "libtp/rhi/Device.h"
#include "libtp/rs/System.h"

/** @brief A place to look from: metres, and degrees to the left and up. */
struct ViewPoint
{
    tp::K_MATH::CVector m_Position;
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
};

/** @brief What the player's hands do from a moment on, for a test that nobody plays. */
struct HandStep
{
    float m_Seconds = 0.0f; // since the player is there
    PlayerInput m_Input;    // the button is pressed only once
    std::optional<int32_t> m_Life; // what the player has from then on, for the gauges
    bool m_bHunts = false;         // goes to the nearest enemy by itself, and strikes
    std::optional<tp::K_MATH::CVector> m_AfterHunt; // where it goes when there is none
    bool m_bFollows = false;                        // goes where the story wants the player to be
};

/** @brief A character to show, and where. */
struct ModelChoice
{
    std::string m_PackName; // empty: none
    std::string m_Motion;   // its name or number; empty: the first
    ViewPoint m_Place;
    bool m_bIsOnFloor = false; // the height of m_Place is then found when the map is there
    std::optional<int32_t> m_Entrance; // of the map, for the player
    std::string m_Player;              // who that is; empty: whom the game begins with
    std::vector<HandStep> m_Hands;     // instead of the devices
    std::vector<WayPlace> m_Way;       // or places to go to
    std::optional<int32_t> m_Weapon;   // the number of the player's; none: the one of the save
    bool m_bDrawsWeapon = false;       // it begins in the hand
    bool m_bHasBook = false;           // the one that flies along, also if the save has none
    bool m_bHasKaine = false;          // who goes along
    bool m_bRunsScript = false;        // the map comes by its script, as in the game
    bool m_bDashesByItself = false;    // whoever runs for some seconds
    bool m_bStrikesAll = false;        // people, too
    bool m_bKnowsAll = false;          // all magic, words and pages about playing
    std::string m_Call;                // a function of the map's script, called once when that is ready; empty: none
    float m_SecondsToCall = 0.0f;      // and has run for so long
    std::vector<int32_t> m_Magics;      // on the four buttons, by the numbers of the save
    std::vector<int32_t> m_EnemyGroups; // of the map's table, put there at the same time
    bool m_bWatchesPeople = false;     // the log says how the people of the map get on
    bool m_bMovesPlayer = false;       // then m_Place is where the player goes when the script is ready
    std::string m_Effect;              // its number or name; it is at m_Place, again and again
    std::string m_EffectPack;          // where it is; empty: with those of the characters
    std::string m_Scene;               // of the story, played as soon as the map is there; empty: none
    int32_t m_SceneCut = 0;            // where it begins
};

/**
 * @brief Loads a map, or a character, or both, and shows what tp::rs draws of it. With a player at an entrance the game's own camera follows
 * it, and keyboard, mouse or pad play. Otherwise the camera flies, which is ours: W, A, S, D and the arrows or a pad's sticks move and turn
 * it, Page Up and Page Down lift it, Shift makes it faster, the space bar takes the character's next motion. 0 to 8 choose what is shown.
 */
class LevelViewTask final : public tp::fwk::GameLoopTask
{
public:
    /**
     * @param Ev the exposure; without one it is what the stage and the picture give.
     * @param Stage whose surroundings the map gets; without one those of the stage with the map's name.
     */
    LevelViewTask(std::string MapName, std::optional<ViewPoint> Start, uint32_t Shown, std::optional<float> Ev,
                  std::optional<StageId> Stage, ModelChoice Model);

    /** @brief Shows whatever map the game brings, instead of one of its own: this is then the game's picture, and not a viewer. */
    void FollowGame(void) noexcept { m_bFollowsGame = true; }

    void SetDetail(const tp::gx::LodOption& Detail) noexcept { m_Renderer.SetLodOption(Detail); }

    /** @brief Of what is said and written. */
    void SetLanguage(TextLanguage Language) noexcept { m_Language = Language; }

    /** @brief A number of the radio that is heard as soon as the map is there, to try one without its script. */
    void SetRadio(int32_t Number) noexcept { m_Radio = Number; }

    /** @brief The same for an information window: its number, and what the tags of its text stand for. */
    void SetInfo(std::vector<int32_t> Numbers) noexcept { m_Info = std::move(Numbers); }

    /** @brief How far the story has come, for a map with its script: these flags are on. */
    void SetFlags(std::vector<int32_t> Flags) noexcept { m_Flags = std::move(Flags); }

    /** @brief What the player has in the map: numbers of things or weapons, and how many. */
    void SetThings(std::vector<std::pair<int32_t, int32_t>> Things, int32_t Money) noexcept
    {
        m_Things = std::move(Things);
        m_Money = Money;
    }

    /** @brief Of the player in the map, from 1 on; 0 leaves what the save says. */
    void SetPlayerLevel(int32_t Level) noexcept { m_PlayerLevel = Level; }

    /** @brief The same for a caption. */
    void SetCaption(std::optional<int32_t> Number) noexcept { m_Caption = Number; }

    /** @brief The same for a talk, in a window of that kind (TalkWindowKind). */
    void SetTalk(int32_t Number, int32_t Kind) noexcept
    {
        m_Talk = Number;
        m_TalkKind = Kind;
    }

    // For SceneViewTask, which plays scenes in the maps that this one shows.

    /** @brief A map that does not come is no reason to end the program: somebody else says so, and goes on. */
    void OutliveMaps(void) noexcept { m_bOutlivesMaps = true; }

    /** @brief The game stands still and its picture stays; only a free camera goes on. */
    void SetHeld(bool Value) noexcept { m_bIsHeld = Value; }

    /**
     * @brief The camera that flies in place of the game's. It begins with the very picture of that one, its roll and its field of view too,
     * but for the depth of field: that would have in focus what the other one looks at.
     */
    void SetFreeCamera(bool Value) noexcept;
    bool HasFreeCamera(void) const noexcept { return m_bHasFreeCamera; }

    /** @brief A piece of the game's time of which nobody sees a picture. */
    void AdvanceGame(float Seconds);

    /** @brief Whether the map is there and can be seen. */
    bool HasPicture(void) const noexcept { return m_bIsCollected; }

    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;
    bool OnFinalize(void) override;

    bool HasFailed(void) const noexcept { return m_bHasFailed; }
    uint64_t GetDrawnFrames(void) const noexcept { return m_DrawnFrames; }

    /** @brief --way. */
    const TestWay& GetWay(void) const noexcept { return m_Way; }

    static constexpr uint32_t kPictureCount = 8;
    static constexpr uint32_t kFinishedPicture = kPictureCount; // behind the post effects, as the game shows it

private:
    static constexpr uint32_t kFramesInFlight = tp::gx::SceneMesh::kFramesInFlight;

    bool HasMap(void) const noexcept { return m_bFollowsGame || !m_MapName.empty(); }
    void LearnAll(void) const;
    bool Prepare(void);
    void PutModelOnFloor(void);
    void CreateModel(void);

    /** @brief Puts the camera so far before the model that all of it is in the picture, as soon as its bones stand somewhere. */
    void FrameModel(void) noexcept;

    CActorModelBase* GetModel(void) const noexcept { return static_cast<CActorModelBase*>(CActor::Find(m_Model)); }

    /** @brief The motion with a number, or the next one behind it that has more than one frame. */
    bool PlayMotion(int32_t Motion);

    /** @brief Starts the chosen effect, and again when it is over. */
    void KeepEffect(void);

    /** @brief Whether the game's camera follows a player: with a --camera of its own the view stays where it is. */
    bool IsPlaying(void) const noexcept;

    /** @brief Whether the picture is that of the game's cameras. */
    bool HasGameCamera(void) const noexcept
    {
        return !m_bHasFreeCamera && (IsPlaying() || CEventMan::GetInstance().HasCamera());
    }

    /** @brief The devices, or what a test has written down for this moment. */
    PlayerInput GetHands(float DeltaSeconds) noexcept;

    /**
     * @brief For runs with --hands: which list of commands the player carries out, how many hits there are, and
     * what life the enemies have, when that changes.
     */
    void LogDeeds(void) noexcept;

    /** @brief For HandStep::m_bHunts: what the hands do now. @param Held FightButton bits that it holds towards the enemy instead of striking */
    PlayerInput Hunt(uint8_t Held, const std::optional<tp::K_MATH::CVector>& AfterHunt, float DeltaSeconds);

    /** @brief For HandStep::m_bFollows. */
    PlayerInput FollowStory(float DeltaSeconds);

    /** @brief A press of the button, but never in the very frame in which a window goes. */
    bool IsTimeToUse(float DeltaSeconds) noexcept;
    WayChase m_Chase;
    std::optional<tp::K_MATH::CVector> m_StoryPlace; // the last one, for the log
    float m_FreeSeconds = 0.0f; // that the player could have used something by now
    void ChoosePicture(void) noexcept;
    void UpdateEnvironment(float DeltaSeconds);
    void MoveCamera(float DeltaSeconds);

    /** @brief Turns, zooms and lifts it by what else there is than for the camera over a map. */
    void MoveFreeCamera(float Speed, float DeltaSeconds);

    /** @brief Where our own camera is; it looks against the third axis. */
    tp::K_MATH::CMatrix GetViewPlace(void) const noexcept;
    tp::rs::SceneCamera MakeCamera(void) const;

    /** @brief Plays the chosen scene, with its sound if it is seen from its beginning. */
    void StartScene(void);

    /** @brief The map's script, and what the player does for it. */
    void UpdateScripts(float DeltaSeconds);

    /** @brief What is heard is heard from the camera. */
    void UpdateListener(void) const;

    /** @brief Says once how much of the map is drawn. */
    void LogCounts(void) const;

    /** @brief Somebody whom a script leads, since the last line about them. */
    struct LedPerson
    {
        const CActor* m_pWho = nullptr;
        tp::K_MATH::CVector m_Last;
        float m_Seconds = 0.0f;
        float m_Way = 0.0f;       // metres on the ground
        float m_MotionWay = 0.0f; // the same out of the motion
        float m_FootWay = 0.0f;   // of the lower foot, which should stay where it is
        std::array<tp::K_MATH::CVector, 2> m_Feet;
    };

    void LogLedPeople(float Seconds);
    void LogPeople(float Seconds, double Milliseconds);

    /** @brief One of the renderer's pictures by itself, over the whole window. */
    void RecordPicture(tp::rhi::CommandList& List, const tp::rhi::SwapchainDesc& Window);

    /** @brief Red, green, blue, and how much of it. */
    using FadeConstants = tp::gx::PassConstants<std::array<float, 4>>;

    void RecordFade(tp::rhi::CommandList& List, const tp::gx::PictureTarget& Picture, const ScreenFade& Fade, FadeConstants& Constants,
                    uint32_t FrameSlot);

    std::string m_MapName;
    std::optional<ViewPoint> m_Start;
    ViewPoint m_View;
    bool m_bFramesModel = false; // still to be done
    uint32_t m_Shown = 0;
    std::optional<float> m_Ev;
    std::optional<StageId> m_Stage;
    TextLanguage m_Language = TextLanguage::English;
    std::optional<int32_t> m_Radio;
    std::optional<int32_t> m_Talk;
    int32_t m_TalkKind = 0;
    std::vector<int32_t> m_Info; // empty: none
    std::optional<int32_t> m_Caption;
    std::vector<int32_t> m_Flags;
    std::vector<std::pair<int32_t, int32_t>> m_Things;
    int32_t m_Money = 0;
    int32_t m_PlayerLevel = 0;
    ModelChoice m_ModelChoice;
    TestWay m_Way;
    bool m_bFollowsGame = false;
    bool m_bOutlivesMaps = false;
    bool m_bIsHeld = false;
    bool m_bHasFreeCamera = false;
    float m_FreeRoll = 0.0f;         // degrees, as the camera had it that it began with; so are
    float m_FreeFieldOfView = 0.0f;  // radians
    float m_FreeNearClip = 0.0f;     // metres
    float m_FreeFarClip = 0.0f;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_ModelPack;
    float m_PlayedSeconds = 0.0f;
    bool m_bLogsLedPeople = false; // from --call on
    std::vector<LedPerson> m_LedPeople;

    /** @brief For --people: where each was when the log last said something, and what the game's part of the frames has taken since. */
    std::unordered_map<const CActor*, tp::K_MATH::CVector> m_PeopleBefore;
    float m_PeopleSeconds = 0.0f;
    std::chrono::steady_clock::time_point m_PeopleSince;
    double m_GameMilliseconds = 0.0;
    int32_t m_GameFrames = 0;
    size_t m_Hand = 0;      // the step in m_Hands that goes on
    const char* m_pDeed = nullptr; // what the player did in the frame before, with m_Hands
    size_t m_HitCount = 0;         // and how many hits there were
    int32_t m_PlayerLife = 0;      // the player's, when it was last told
    int32_t m_PlayerGuard = 0;     // and its guard
    bool m_bLogsEnemies = false;   // and how far away they are, every
    float m_NextPlaces = 0.0f;     // few seconds
    int32_t m_PlayerMagic = -1;    // whole magic power of the player
    std::string m_Lives;           // and what life was left to the enemies
    std::string m_Bosses;          // and what those did who are two
    CActor::Handle m_Model; // the character that is shown, one of ActorMan's
    int32_t m_Motion = -1;  // what it does
    SceneSurroundings m_Surroundings;
    bool m_bIsPlaced = false;    // whether the camera's place has chosen the surroundings
    float m_Seconds = 0.0f;
    float m_DeltaSeconds = 0.0f;
    bool m_bIsPrepared = false;
    bool m_bIsCollected = false;
    bool m_bHasFailed = false;
    uint64_t m_DrawnFrames = 0;

    tp::rs::System m_Renderer;
    BackgroundScene m_Background;
    EffectMeshes m_EffectMeshes;
    tp::effect_lib::CEffectHandle m_ChosenEffect;
    AppDecalManager::Id m_ChosenDecal = 0;
    bool m_bHasShownEffect = false;
    std::array<tp::rhi::RefPtr<tp::rhi::CommandList>, kFramesInFlight> m_Lists;
    std::array<tp::rhi::RefPtr<tp::rhi::PipelineState>, kPictureCount> m_Pictures;
    tp::rhi::RefPtr<tp::rhi::PipelineState> m_FadePicture;
    FadeConstants m_FadeColour; // of the scripts
    FadeConstants m_SceneFadeColour;
    tp::rhi::RefPtr<tp::rhi::Sampler> m_Sampler;
};
