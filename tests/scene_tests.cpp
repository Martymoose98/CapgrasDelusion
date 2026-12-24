/**
 * @brief Checks of the scenes of the story, without game files: their text, the camera's file, the clock, skipping, and where a sound is.
 * Ours: the scene and the files in here are written for the test. A failed check prints its line; the exit code is the number of failures.
 */
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "game/CCamera.h"
#include "game/CEventMan.h"
#include "game/EventPast.h"
#include "game/EventSceneLists.h"
#include "game/CPathCamera.h"
#include "game/CLightMan.h"
#include "game/CSnowCamera.h"
#include "game/EventCurves.h"
#include "game/EventLights.h"
#include "game/EventSceneText.h"
#include "game/InputManager.h"
#include "game/PathFile.h"
#include "game/PlayerInput.h"
#include "game/ScreenEffects.h"
#include "game/ScreenFade.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptEventItem.h"
#include "game/SkipMan.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "wwise/CAkPositionRepository.h"

using tp::effect_lib::CEmtCameraPlayer;
using tp::effect_lib::EmtHeader;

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

static bool IsNear(double Left, double Right) noexcept
{
    static constexpr double kEnough = 1.0e-5;

    return std::abs(Left - Right) < kEnough;
}

/** @brief Two cuts of 6 and 132 frames, and something of every kind of line that is built. */
static constexpr std::string_view kScene = "// a comment\r\n"
                                           "FADE_OUT=5,12,18\r\n"
                                           "$\r\n"
                                           "CUT_NAME=CUT\r\n"
                                           "Z_NEAR=0.25\r\n"
                                           "EFFECT_SPEED=2\r\n"
                                           "  CAMERA=First_cam.emt,0,6\r\n"
                                           "OFFSET=1.0,2.0,3.0\r\n"
                                           "AREA=12,0\r\n"
                                           "AREA=-1,3,30\r\n"
                                           "AREA=-100,3,30,0,4\r\n"
                                           "FADE_IN=1,0,6\r\n"
                                           "SOMETHING=1\r\n"
                                           "OFFSET=9,9,9\r\n"
                                           "$\r\n"
                                           "$\r\n"
                                           "CAMERA=Second_cam.emt,2,134,0.5,0,0,0,0,0\r\n"
                                           "SOMEBODY=not_there,-1,0,-1,1\r\n"
                                           "OFFSET=4,5,6\r\n"
                                           "SOMEBODY=a_way,path.emt,30\r\n"
                                           "SCALE=2,2,2\r\n"
                                           "DRAW=SOMEBODY,1,1,12\r\n"
                                           "MOTION=SOMEBODY,1,runs,6,1,60,1.5,7,3\r\n"
                                           "ADD_MOTION=SOMEBODY,0,smiles,0,0,0,1.00,0,1\r\n"
                                           "SCREEN=A_card,6,12\r\n"
                                           "EFFECT=440,0,Way.emt,12,60,30\r\n"
                                           "EFFECT=7,1,0.5,-1,2,6,12\r\n"
                                           "EFFECT=9,0,SOMEBODY,1,40,0,30\r\n"
                                           "END_CUT=\r\n"
                                           "$\r\n";

static std::span<const uint8_t> GetBytes(std::string_view Text) noexcept
{
    return { reinterpret_cast<const uint8_t*>(Text.data()), Text.size() };
}

static void TestText(void)
{
    const EventSceneText Scene = ReadEventSceneText(GetBytes(kScene));

    CHECK(Scene.m_Cuts.size() == 2); // the empty block is none
    CHECK(Scene.m_Scene.m_Fades.size() == 1 && !Scene.m_Scene.m_Fades[0].m_bShowsPicture && Scene.m_Scene.m_Fades[0].m_Colour == 5);
    CHECK(IsNear(Scene.m_Scene.m_Fades[0].m_Start, 0.2) && IsNear(Scene.m_Scene.m_Fades[0].m_End, 0.3));

    const EventBlock& First = Scene.m_Cuts[0];
    CHECK(First.m_Camera.m_File == "First_cam" && First.m_Camera.m_Start == 0.0 && IsNear(First.m_Camera.m_Length, 0.1));
    CHECK(First.m_Camera.m_Place.m_Offset.m_Y == 2.0f && First.m_NearClip == 0.25f && First.m_EffectSpeed == 2.0f && !First.m_bIsLast);

    // A scene's own area, one of the map, and one that there is not; the wind goes along unless it has a number of its own.
    CHECK(First.m_Areas.size() == 3 && First.m_Areas[0].m_Number == 76 && First.m_Areas[0].m_WindNumber == 76);
    CHECK(First.m_Areas[1].m_Number == 1 && First.m_Areas[1].m_WindNumber == 1 && IsNear(First.m_Areas[1].m_Seconds, 0.5));
    CHECK(First.m_Areas[2].m_Number == 0 && First.m_Areas[2].m_WindNumber == 4);

    const EventBlock& Second = Scene.m_Cuts[1];
    CHECK(IsNear(Second.m_Camera.m_Start, 2.0 / 60.0) && IsNear(Second.m_Camera.m_Length, 2.2) && IsNear(Second.m_Beginning, 0.1));
    CHECK(Second.m_Camera.m_Place.m_Offset.m_X == 0.5f && Second.m_bIsLast && IsNear(Scene.m_Length, 2.3));

    // Two actors with one model are told apart by their order, and what stands behind a line moves its actor.
    CHECK(Second.m_Models.size() == 2 && Second.m_Models[0].m_Name == "somebody" && Second.m_Models[0].m_Number == 0);
    CHECK(Second.m_Models[0].m_Place.m_Offset.m_Z == 6.0f && Second.m_Models[0].m_PathFile.empty() && Second.m_Models[0].m_Group == -1);
    CHECK(Second.m_Models[1].m_Number == 1 && Second.m_Models[1].m_PathFile == "path.emt");
    CHECK(Second.m_Models[1].m_Place.m_Scale.m_Y == 2.0f && Second.m_Shows.size() == 1);
    CHECK(Second.m_Shows[0].IsFor("somebody", 1) && Second.m_Shows[0].m_bIsOn && Second.m_Shows[0].m_Frame == 12.0f);

    CHECK(Second.m_Motions.size() == 2);
    const EventMotion& Runs = Second.m_Motions[0];
    CHECK(Runs.IsFor("somebody", 1) && Runs.m_Motion == "runs" && !Runs.m_bIsAdded && Runs.m_bLoops);
    CHECK(Runs.m_Root == EventMotion::Root::Moves);
    CHECK(IsNear(Runs.m_BlendSeconds, 0.1) && IsNear(Runs.m_Start, 1.0) && Runs.m_Speed == 1.5f && Runs.m_Frame == 7.0f);
    CHECK(Second.m_Motions[1].m_bIsAdded && Second.m_Motions[1].m_Root == EventMotion::Root::AtFirstSample);
    CHECK(Second.m_Cards.size() == 1 && Second.m_Cards[0].m_Name == "A_card" && IsNear(Second.m_Cards[0].m_End, 0.2));

    // Effects go along an animation, stand at a point, or are on a part of an actor. The second number belongs to none of that.
    CHECK(Second.m_Effects.size() == 3);
    const EventEffect& OnPath = Second.m_Effects[0];
    CHECK(OnPath.m_Number == 440 && OnPath.m_PathFile == "Way.emt" && OnPath.m_Model.empty() && IsNear(OnPath.m_PathOffset, 0.5));
    CHECK(IsNear(OnPath.m_Start, 0.2) && IsNear(OnPath.m_End, 1.0));

    const EventEffect& AtPoint = Second.m_Effects[1];
    CHECK(AtPoint.m_PathFile.empty() && AtPoint.m_Model.empty() && IsNear(AtPoint.m_Start, 0.1) && IsNear(AtPoint.m_End, 0.2));
    CHECK(AtPoint.m_Point.m_X == 0.5f && AtPoint.m_Point.m_Y == -1.0f && AtPoint.m_Point.m_Z == 2.0f);

    const EventEffect& OnActor = Second.m_Effects[2];
    CHECK(OnActor.m_Model == "somebody" && OnActor.m_ModelNumber == 1 && OnActor.m_Part == 40 && OnActor.m_PathFile.empty());
    CHECK(OnActor.m_Start == 0.0f && IsNear(OnActor.m_End, 0.5));

    const EventSceneLine Line(" KEY = 0x10, text ,-2.5e1;7");
    CHECK(Line.GetKey() == "KEY" && Line.GetCount() == 4 && Line.GetInt(0) == 16 && Line.GetInt(1, 5) == 5);
    CHECK(Line.GetFloat(2) == -25.0f && Line.GetInt(3) == 7 && Line.GetInt(4, 9) == 9 && *Line.GetText(4) == '\0');
    CHECK(EventSceneLine(" ;,").IsEmpty() && ReadEventSceneText({}).m_Cuts.empty());
}

/** @brief A file with one camera of 7 curves: it goes along x by a metre a frame, half turned about y, and opens by a tenth a frame. */
static std::vector<uint32_t> MakeCamera(uint32_t FrameCount, uint32_t OwnFrameCount)
{
    static constexpr uint32_t kHeaderWords = 7;
    static constexpr uint32_t kCurveCount = 7;
    static constexpr uint32_t kCurveWords = sizeof(EmtHeader::Curve) / sizeof(uint32_t);
    static constexpr uint32_t kLength = kHeaderWords;
    static constexpr uint32_t kCameras = kLength + 2;
    static constexpr uint32_t kTable = kCameras + 4;
    static constexpr uint32_t kOwnLength = kTable + kCurveCount;
    static constexpr uint32_t kCurves = kOwnLength + 3;
    static constexpr uint32_t kSamples = kCurves + kCurveCount * kCurveWords;
    static constexpr uint32_t kVersion = 1 | 2 << 16; // 1.2: the first with lengths of their own
    static constexpr uint32_t kPositionX = 3;
    static constexpr uint32_t kFieldOfView = 6;

    std::vector<uint32_t> File(kSamples + 2 * (1 + size_t{ FrameCount }));
    const auto SetFloat = [&File](uint32_t Word, float Value) { memcpy(&File[Word], &Value, sizeof(Value)); };
    const auto Point = [&File](uint32_t Word, uint32_t Target) { File[Word] = (Target - Word) * sizeof(uint32_t); };

    memcpy(File.data(), "EVMT", sizeof(uint32_t));
    File[1] = kVersion;
    Point(2, kLength);
    File[5] = kCurveCount;
    Point(6, kCameras);
    File[kLength] = FrameCount;
    SetFloat(kLength + 1, 30.0f); // which nobody believes
    File[kCameras] = 1;
    Point(kCameras + 2, kTable);
    Point(kCameras + 3, kOwnLength);
    File[kOwnLength] = OwnFrameCount;

    for (uint32_t Index = 0; Index < kCurveCount; ++Index)
    {
        const uint32_t Curve = kCurves + Index * kCurveWords;
        Point(kTable + Index, Curve);
        File[Curve] = EmtHeader::Curve::Constant;
    }

    SetFloat(kCurves + kCurveWords + 1, std::numbers::pi_v<float> / 2.0f);

    for (uint32_t Moving = 0; Moving < 2; ++Moving)
    {
        const uint32_t Curve = kCurves + (Moving == 0 ? kPositionX : kFieldOfView) * kCurveWords;
        const uint32_t Samples = kSamples + Moving * (1 + FrameCount);
        File[Curve] = EmtHeader::Curve::SampleFloat;
        Point(Curve + 1, Samples);
        File[Samples] = FrameCount;

        for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
        {
            SetFloat(Samples + 1 + Frame, static_cast<float>(Frame) * (Moving == 0 ? 1.0f : 0.1f));
        }
    }

    return File;
}

static CEmtCameraPlayer MakePlayer(const std::vector<uint32_t>& File, size_t Words)
{
    return { capgras::ByteRange(File.data(), Words * sizeof(uint32_t)), reinterpret_cast<const EmtHeader*>(File.data()) };
}

static void TestCamera(void)
{
    const std::vector<uint32_t> File = MakeCamera(13, 7);
    const CEmtCameraPlayer Path = MakePlayer(File, File.size());

    CHECK(Path.IsReady() && IsNear(Path.GetLength(), 7.0 / 60.0) && IsNear(Path.GetEnd(), 0.1));
    CHECK(!MakePlayer(File, File.size() - 1).IsReady() && !CEmtCameraPlayer().IsReady());

    const CEmtCameraPlayer::View View = Path.GetView(2.5f / 60.0f);
    CHECK(IsNear(View.m_Matrix.m_Rows[0][3], 2.5) && IsNear(View.m_FieldOfView, 0.25) && IsNear(View.m_Matrix.m_Rows[0][2], 1.0));

    // The camera looks along its third column, so against that of the file; it stops at its last sample.
    CPathCamera Camera;
    CHECK(!Camera.SetPath(CEmtCameraPlayer()) && Camera.SetPath(Path));
    Camera.SetPlace(EventPlace{ { 0.0f, 5.0f, 0.0f } }.GetMatrix());
    Camera.Start(0.0f, 1.0f);
    Camera.MoveTo(1.0f / 60.0f);
    CHECK(!Camera.HasEnded() && IsNear(Camera.GetMatrix().m_Rows[0][2], -1.0) && IsNear(Camera.GetMatrix().m_Rows[1][3], 5.0));
    Camera.MoveTo(0.5f);
    CHECK(Camera.HasEnded() && IsNear(Camera.GetMatrix().m_Rows[0][3], 6.0) && IsNear(Camera.GetFieldOfView(), 0.6));
}

/** @brief The scene of the test, ready to begin. */
static CEventMan& PrepareScene(const std::vector<uint32_t>& First, const std::vector<uint32_t>& Second)
{
    CEventMan& Scenes = CEventMan::GetInstance();
    Scenes.SetScene(ReadEventSceneText(GetBytes(kScene)), { { "First_cam", MakePlayer(First, First.size()) },
                                                            { "Second_cam", MakePlayer(Second, Second.size()) } });

    return Scenes;
}

/** @brief One that a room of the map has. */
class RoomCamera final : public CCamera
{
public:
    void Calculate(bool /*IsActive*/, float /*Seconds*/) override {}
};

/** @brief Without a sound the scene goes by the frames; the function of the script comes when it is over. */
static void TestClock(void)
{
    static constexpr float kFrame = 1.0f / 60.0f;
    static constexpr int32_t kTooMany = 400;

    const std::vector<uint32_t> First = MakeCamera(6, 6);
    const std::vector<uint32_t> Second = MakeCamera(140, 140);
    CEventMan& Scenes = PrepareScene(First, Second);
    ScriptEventItem& Item = ScriptEventItem::GetInstance();
    ScriptCallbacks& Callbacks = ScriptCallbacks::GetInstance();
    Callbacks.Clear();

    CameraManager& Cameras = CameraManager::GetInstance();
    RoomCamera Room;
    Cameras.Add(Room);
    Cameras.SetActive(Room);

    // While the script waits for the scene to begin, the camera is still free to change.
    CHECK(Item.Begin(0, "Over", {}) && !Item.Begin(0, "Another", {}) && Item.IsWaiting());
    Cameras.SetActive(CSnowCamera::GetInstance());
    CHECK(Cameras.IsActive(CSnowCamera::GetInstance()));
    Cameras.SetActive(Room);
    Item.Update();
    CHECK(Scenes.IsRunning() && Scenes.GetCut() == 0 && ScreenFade::GetSceneInstance().GetCover() == 1.0f);

    // The scene keeps its own.
    CHECK(Cameras.IsActive(CPathCamera::GetInstance()));
    Cameras.SetActive(Room);
    CHECK(Cameras.IsActive(CPathCamera::GetInstance()));

    int32_t Frames = 0;
    int32_t FirstOfSecondCut = 0;

    for (; Scenes.IsRunning() && Frames < kTooMany; ++Frames)
    {
        Scenes.Execute(kFrame);
        FirstOfSecondCut += Scenes.GetCut() == 0 ? 1 : 0;
    }

    // The first camera is at its last sample a frame before its cut is over, the second goes on behind its cut; either is seen a frame later.
    CHECK(FirstOfSecondCut == 5 && Frames == 139 && Scenes.GetCut() == 1);
    CHECK(!Callbacks.TakeNext(false));

    for (Frames = 0; Item.IsWaiting() && Frames < kTooMany; ++Frames)
    {
        Item.Update();
        Scenes.Execute(kFrame);
    }

    std::optional<ScriptCallbacks::Call> Call = Callbacks.TakeNext(false);
    CHECK(Frames == 4 && Call && Call->m_Function == "Over" && Call->m_Arguments[0].GetInt() == 0 && !Scenes.IsLoaded());

    // The camera from before it comes back.
    CHECK(Cameras.IsActive(Room));

    // One that is not there is over at once, and one that is skipped says so.
    Item.Begin(0, "Missing", {});
    Item.Update();
    Call = Callbacks.TakeNext(false);
    CHECK(Call && Call->m_Function == "Missing" && !Item.IsWaiting());

    PrepareScene(First, Second);
    Item.Begin(1, "Skipped", {});
    Item.Update();
    CHECK(Scenes.GetCut() == 1 && IsNear(Scenes.GetSceneTime(), 0.1));
    // Anything brings the note, at first Escape too; then that skips, but not in the first fifth of a second.
    static constexpr int32_t kEarly = 5;
    static constexpr int32_t kLater = 20;
    static constexpr SkipInput kEscape = { true, true };
    SkipMan& Skip = SkipMan::GetInstance();

    for (Frames = 0; Item.IsWaiting() && Frames < kTooMany; ++Frames)
    {
        const bool IsPressed = Frames == 0 || Frames == kEarly || Frames == kLater;
        Skip.Update(kFrame, IsPressed ? kEscape : SkipInput());
        CHECK(Skip.IsWanted() == (Frames == kLater));
        Item.Update();
        Scenes.Execute(kFrame);
        ScreenFade::GetSceneInstance().Update(kFrame);
    }

    // After a skipped one, too, though the scene's has not come to its end.
    CHECK(Cameras.IsActive(Room));

    Call = Callbacks.TakeNext(false);
    CHECK(Call && Call->m_Function == "Skipped" && Call->m_Arguments[0].GetInt() == (Scenes.HasBeenSkipped() ? 1 : 0));
    CHECK(Scenes.HasBeenSkipped());

    // Without one before it, it is the free camera.
    Cameras.Remove(Room);
    CHECK(Cameras.GetActive() == nullptr);
    PrepareScene(First, Second).Start({});
    Scenes.Release(0);
    CHECK(Cameras.IsActive(CSnowCamera::GetInstance()));
}

static const EventShow* FindParts(const EventPast& Past, int32_t Parts)
{
    const auto Found = std::ranges::find(Past.m_Parts, Parts, &EventShow::m_Parts);

    return Found != Past.m_Parts.end() ? &*Found : nullptr;
}

/** @brief What cuts leave behind for those after them, whichever way one comes there. */
static void TestPast(void)
{
    static constexpr std::string_view kCuts = "AREA=7,0\r\n"
                                              "$\r\n"
                                              "CAMERA=First_cam.emt,0,60\r\n"
                                              "SOMEBODY=stands,-1,0\r\n"
                                              "MOTION=SOMEBODY,0,sits,0,0,30,1.0,0,1\r\n"
                                              "MOTION=SOMEBODY,0,never,0,0,90,1.0,0,1\r\n"
                                              "DRAW_PARTS=SOMEBODY,0,1,0,0\r\n"
                                              "DRAW_PARTS=SOMEBODY,0,2,1,30\r\n"
                                              "DRAW_PARTS=SOMEBODY,0,3,1,61\r\n"
                                              "DRAW=SOMEBODY,0,0,0\r\n"
                                              "AREA=2,0\r\n"
                                              "FADE_OUT=1,30,45\r\n"
                                              "$\r\n"
                                              "CAMERA=First_cam.emt,0,60\r\n"
                                              "SOMEBODY=stands,-1,0\r\n"
                                              "DRAW_PARTS=SOMEBODY,0,1,1,0\r\n"
                                              "FADE_IN=1,30,90\r\n"
                                              "$\r\n"
                                              "CAMERA=Second_cam.emt,0,60\r\n"
                                              "AREA=3,0\r\n"
                                              "$\r\n";

    const EventSceneText Scene = ReadEventSceneText(GetBytes(kCuts));
    CHECK(Scene.m_Cuts.size() == 3);

    const EventPast None = FindEventPast(Scene, 0);
    CHECK(None.m_Parts.empty() && None.m_Motions.empty() && !None.m_Area && !None.m_Fade);

    // The first cut hides one part and shows another; what stands behind its end is never reached, and the whole actor is no matter of it.
    const EventPast First = FindEventPast(Scene, 1);
    CHECK(First.m_Parts.size() == 2 && !FindParts(First, 1)->m_bIsOn && FindParts(First, 2)->m_bIsOn && FindParts(First, 3) == nullptr);
    CHECK(First.m_Area && First.m_Area->m_Number == GetEventAreaNumber(2));
    CHECK(First.m_Fade && !First.m_Fade->m_bShowsPicture && First.m_FadeSecondsLeft == 0.0f);
    CHECK(First.m_Motions.size() == 2 && First.m_Motions[0].m_pLine == nullptr && IsNear(First.m_Motions[0].m_Seconds, 1.0));
    CHECK(First.m_Motions[1].m_Name == "sits" && IsNear(First.m_Motions[1].m_Seconds, 0.5));

    // The second one takes the first part back, chooses no light, and its fade still goes on when it ends.
    const EventPast Second = FindEventPast(Scene, 2);
    CHECK(Second.m_Parts.size() == 2 && FindParts(Second, 1)->m_bIsOn && FindParts(Second, 2)->m_bIsOn);
    CHECK(Second.m_Area && Second.m_Area->m_Number == GetEventAreaNumber(2));
    CHECK(Second.m_Fade && Second.m_Fade->m_bShowsPicture && IsNear(Second.m_FadeSecondsLeft, 0.5));
    CHECK(Second.m_Motions.size() == 3 && IsNear(Second.m_Motions[1].m_Seconds, 1.5));

    // Back and on in a running scene: the first cut leaves the picture dark, and nothing of that is there at its own beginning.
    const std::vector<uint32_t> Path = MakeCamera(70, 70);
    CEventMan& Scenes = CEventMan::GetInstance();
    const ScreenFade& Fade = ScreenFade::GetSceneInstance();
    Scenes.SetScene(ReadEventSceneText(GetBytes(kCuts)),
                    { { "First_cam", MakePlayer(Path, Path.size()) }, { "Second_cam", MakePlayer(Path, Path.size()) } });
    CHECK(Scenes.Start({}));
    Scenes.GoToCut(1);
    CHECK(Scenes.GetCut() == 1 && IsNear(Scenes.GetSceneTime(), 1.0) && Fade.GetCoverToCome() == 1.0f);
    Scenes.GoToCut(2);
    CHECK(Scenes.GetCut() == 2 && Fade.GetCoverToCome() == 0.0f);
    Scenes.GoToCut(1);
    CHECK(Scenes.GetCut() == 1 && Fade.GetCoverToCome() == 1.0f);
    Scenes.GoToCut(0);
    CHECK(Scenes.GetCut() == 0 && Scenes.GetSceneTime() == 0.0 && Fade.GetCoverToCome() == 0.0f);
    Scenes.GoToCut(3);
    CHECK(Scenes.GetCut() == 0 && Scenes.IsRunning());
    Scenes.Release(0);
}

/** @brief The four kinds of lines, as the scenes write them, with other numbers. */
static void TestBlurLines(void)
{
    static constexpr std::string_view kBlurs = "$\nCAMERA=one.emt,0,120\nCAMERA_BLUR=0.50,0.10,30,60\n"
                                               "RADIAL_BLUR=8.0,-9.0,2.5,0.40,0.50,0,60,120\nRADIAL_BLUR=0.25,0.75,1.00,0.80,0,90,120\n"
                                               "DIRECTION_BLUR=0.00,0.30,1.00,1,0,120\nCROSS_FADE=60,120\n$\n";
    using Kind = EventBlur::Kind;

    const EventSceneText Scene = ReadEventSceneText(GetBytes(kBlurs));
    CHECK(Scene.m_UnbuiltLines.empty() && Scene.m_Cuts.size() == 1 && Scene.m_Cuts[0].m_Blurs.size() == 5);

    if (Scene.m_Cuts.size() != 1 || Scene.m_Cuts[0].m_Blurs.size() != 5)
    {
        return;
    }

    const std::vector<EventBlur>& Blurs = Scene.m_Cuts[0].m_Blurs;
    CHECK(Blurs[0].m_Kind == Kind::Camera && Blurs[0].m_Strength == 0.5f && Blurs[0].m_Decay == 0.1f && Blurs[0].m_Start == 0.5f &&
          Blurs[0].m_End == 1.0f);
    CHECK(Blurs[1].m_Kind == Kind::Radial && !Blurs[1].m_bIsOnScreen && Blurs[1].m_Place.m_Z == 2.5f && Blurs[1].m_Length == 0.4f &&
          Blurs[1].m_Strength == 0.5f && Blurs[1].m_Start == 1.0f);
    CHECK(Blurs[2].m_bIsOnScreen && Blurs[2].m_Place.m_Y == 0.75f && Blurs[2].m_Length == 1.0f && Blurs[2].m_Strength == 0.8f &&
          std::fabs(Blurs[2].m_Start - 1.5f) < 1.0e-5f);
    CHECK(Blurs[3].m_Kind == Kind::Direction && Blurs[3].m_Length == 0.3f && Blurs[3].m_Strength == 1.0f && Blurs[3].m_End == 2.0f);
    CHECK(Blurs[4].m_Kind == Kind::CrossFade && Blurs[4].m_Start == 1.0f && Blurs[4].m_End == 2.0f);
}

/** @brief What is asked for, and what becomes of it over time, at any frame rate. */
static void TestScreenEffects(void)
{
    static constexpr float kNear = 0.02f;
    static constexpr float kNearBetweenFrames = 0.06f; // the last whole frame before it gets less counts as one

    snow::ScreenEffects& Picture = snow::ScreenEffects::GetInstance();

    for (const float FrameRate : { 60.0f, 240.0f })
    {
        const auto Go = [&](float Seconds)
        {
            for (int32_t Frame = 0; Frame < static_cast<int32_t>(Seconds * FrameRate + 0.5f); ++Frame)
            {
                Picture.Update(1.0f / FrameRate);
            }
        };
        const auto Get = [&Picture](void)
        {
            tp::gx::PfxSettings Settings;
            Picture.Fill(Settings);

            return Settings;
        };

        // The camera's blur stays, then loses a tenth in every sixtieth of a second.
        Picture.Reset();
        CHECK(Get().m_FeedbackBlur.m_bEnabled == 0 && Get().m_RadialBlur.m_bEnabled == 0 && Get().m_Diffusion.m_bEnabled == 0);
        Picture.SetCameraBlur(0.5f, 0.8f, 0.1f);
        Go(0.4f);
        CHECK(Get().m_FeedbackBlur.m_bEnabled == 1 && Get().m_FeedbackBlur.m_Strength == 0.8f);
        Go(0.2f);
        CHECK(std::fabs(Get().m_FeedbackBlur.m_Strength - 0.8f * std::pow(0.9f, 6.0f)) < kNearBetweenFrames);
        Go(1.0f);
        CHECK(Get().m_FeedbackBlur.m_bEnabled == 0);

        // A cross-fade falls in a straight line, and no camera's blur disturbs it.
        Picture.SetCrossFade(1.0f);
        Picture.SetCameraBlur(1.0f, 0.1f, 0.1f);
        Go(0.25f);
        CHECK(std::fabs(Get().m_FeedbackBlur.m_Strength - 0.75f) < kNear);
        Go(0.8f);
        CHECK(Get().m_FeedbackBlur.m_bEnabled == 0);

        Picture.SetRadialBlurOnScreen(0.25f, 0.75f, { 0.2f, 1.0f, 2.0f }, 1.0f);
        Go(0.5f);
        CHECK(Get().m_RadialBlur.m_Center[1] == 0.75f && Get().m_RadialBlur.m_Length == 0.2f && Get().m_RadialBlur.m_bIsDirection == 0);
        CHECK(Get().m_RadialBlur.m_DistancePower == 2.0f && std::fabs(Get().m_RadialBlur.m_BlendFactor - 0.5f) < kNear);
        Go(0.6f);
        CHECK(Get().m_RadialBlur.m_bEnabled == 0);

        Picture.SetSteadyBlur(1.0f, 0.0f, { 0.1f, 0.5f, 1.0f }, true);
        Go(2.0f);
        CHECK(Get().m_RadialBlur.m_bIsDirection == 1 && Get().m_RadialBlur.m_BlendFactor == 0.5f);

        Picture.SetDiffusion({ 1.0f, 1.0f, 1.0f, 1.0f }, { 8.0f, 0.0f, 2.0f, 1.0f });
        Go(0.5f);
        CHECK(std::fabs(Get().m_Diffusion.m_BlendFactor - 0.5f) < kNear && Get().m_Diffusion.m_Variance == 8.0f);
        Go(2.0f);
        CHECK(std::fabs(Get().m_Diffusion.m_BlendFactor - 0.5f) < kNear && std::fabs(Get().m_Diffusion.m_Variance - 4.0f) < 8.0f * kNear);
    }

    // A place in the world, seen by a camera at the origin that looks along -z; then one behind it.
    tp::gx::PfxSettings Settings;
    Settings.m_Projection = tp::K_MATH::MakeProjection(std::numbers::pi_v<float> / 2.0f, 1.0f, 0.1f, 100.0f);
    Settings.m_ColorFilter.m_Saturation = 0.5f;
    Settings.m_ColorFilter.m_bEnabled = 1;
    Picture.SetRadialBlur({ 1.0f, 2.0f, -4.0f }, { 1.0f, 1.0f }, 1.0f);
    Picture.SetLessColor(true, 0.5f);
    Picture.Fill(Settings);
    CHECK(std::fabs(Settings.m_RadialBlur.m_Center[0] - 0.625f) < 1.0e-5f && std::fabs(Settings.m_RadialBlur.m_Center[1] - 0.25f) < 1.0e-5f);
    CHECK(Settings.m_ColorFilter.m_Saturation == 0.25f);
    Picture.SetRadialBlur({ 1.0f, 2.0f, 4.0f }, { 1.0f, 1.0f }, 1.0f);
    Picture.Fill(Settings);
    CHECK(Settings.m_RadialBlur.m_bEnabled == 0);

    Picture.Reset();
}

/** @brief The same for a scene that has no text: what its lists say of an actor becomes the lines that a text would have. */
static void TestLists(void)
{
    // An offset counts from its own place, as in a file.
    struct Source
    {
        EventCutModel m_Model = {};
        EventCutModel::Motion m_Motions[2] = {};
        EventCutModel::Parts m_Parts = {};
        char m_Name[8] = "WHO010";
        char m_First[8] = "stands";
        char m_Second[8] = "sits";
    } Data;

    const auto Point = [](auto& Offset, const auto& Target)
    {
        const auto Way = static_cast<int32_t>(reinterpret_cast<const uint8_t*>(&Target) - reinterpret_cast<const uint8_t*>(&Offset));
        memcpy(&Offset, &Way, sizeof(Way));
    };

    Data.m_Model.m_Type = EventCutModel::kType;
    Data.m_Model.m_Group = -1;
    Data.m_Model.m_StartFrame = 12;
    Data.m_Model.m_EndFrame = 60;
    Data.m_Model.m_MotionCount = 2;
    Data.m_Model.m_PartsCount = 1;
    Data.m_Motions[1].m_StartFrame = 30;
    Data.m_Motions[1].m_Root = 1;
    Data.m_Parts.m_Number = 100;
    Point(Data.m_Model.m_Model, Data.m_Name);
    Point(Data.m_Model.m_Motions, Data.m_Motions);
    Point(Data.m_Model.m_Parts, Data.m_Parts);
    Point(Data.m_Motions[0].m_Name, Data.m_First);
    Point(Data.m_Motions[1].m_Name, Data.m_Second);

    EventBlock Block;
    AddEventModel(Data.m_Model, Block);
    AddEventModel(Data.m_Model, Block);

    CHECK(Block.m_Models.size() == 2 && Block.m_Models[0].m_Name == "who010" && Block.m_Models[1].m_Number == 1);
    CHECK(Block.m_Models[0].m_Motion == "stands" && Block.m_Models[0].m_Group == -1);
    CHECK(Block.m_Motions.size() == 4 && Block.m_Motions[1].m_Motion == "sits" && IsNear(Block.m_Motions[1].m_Start, 0.5));
    CHECK(Block.m_Motions[0].m_Root == EventMotion::Root::Stays && Block.m_Motions[1].m_Root == EventMotion::Root::AtFirstSample);

    // Away until its first frame, there until its last, and then its parts.
    CHECK(Block.m_Shows.size() == 8 && !Block.m_Shows[0].m_bIsOn && Block.m_Shows[1].m_bIsOn && Block.m_Shows[1].m_Frame == 12.0f);
    CHECK(!Block.m_Shows[2].m_bIsOn && Block.m_Shows[2].m_Frame == 61.0f && Block.m_Shows[3].m_Parts == 100);
}

/** @brief A light of a cut: it shines while the cut's time is in its own, and one that comes or goes does so evenly. */
static void TestLights(void)
{
    static constexpr float kNone = -1.0f / 60.0f;

    CHECK(GetEventLightFade(5.0f, kNone, kNone) == 1.0f);
    CHECK(GetEventLightFade(1.0f, 2.0f, 4.0f) == 1.0f && IsNear(GetEventLightFade(3.0f, 2.0f, 4.0f), 0.5));
    CHECK(GetEventLightFade(4.0f, 2.0f, 4.0f) == 0.0f && GetEventLightFade(9.0f, 2.0f, 4.0f) == 0.0f);

    // With its end before its start it comes instead.
    CHECK(GetEventLightFade(0.5f, 2.0f, 1.0f) == 0.0f && IsNear(GetEventLightFade(1.25f, 2.0f, 1.0f), 0.25));
    CHECK(GetEventLightFade(3.0f, 2.0f, 1.0f) == 1.0f);

    EventCutLight Source = {};
    Source.m_Type = EventCutLight::kType;
    Source.m_StartFrame = 60;
    Source.m_EndFrame = 120;
    Source.m_FadeStart = Source.m_FadeEnd = -1;
    Source.m_Kind = EventCutLight::Kind::SpotFixed;
    Source.m_Position[1] = 3.0f;
    Source.m_Rotation[0] = 90.0f;
    Source.m_InnerAngle = Source.m_OuterAngle = 90.0f;
    Source.m_Intensity = 7.0f;

    EventLights Lights;
    Lights.Add(Source, 2, EventCurves());
    const std::vector<SpotLight>& Shining = CLightMan::GetInstance().GetSceneSpotLights();

    for (const auto& [Cut, Seconds, IsOn] : { std::tuple(1, 1.5f, false), std::tuple(2, 0.9f, false), std::tuple(2, 2.1f, false),
                                              std::tuple(2, 1.5f, true) })
    {
        Lights.Shine(Cut, 0.0f, Seconds);
        CHECK(Shining.size() == (IsOn ? 1u : 0u));
    }

    // Turned by a right angle about x, what shone down shines along -z; a cone without a soft edge gets the least of one.
    CHECK(IsNear(Shining[0].m_Direction.m_Z, -1.0) && IsNear(Shining[0].m_Direction.m_Y, 0.0) && Shining[0].m_Position.m_Y == 3.0f);
    CHECK(Shining[0].m_Intensity == 7.0f && Shining[0].m_OuterAngle > Shining[0].m_InnerAngle);
    Lights.Clear();
    CHECK(Shining.empty());
}

/** @brief A light that an animation has, in a file without anything else, which says nothing but the same in every frame. */
static void TestLightPath(void)
{
    using tp::effect_lib::CEmtLightPlayer;
    using tp::effect_lib::EmtLightHeader;

    static constexpr uint32_t kCurves = 17;

    struct File
    {
        EmtLightHeader m_Header = {};
        EmtHeader::Length m_Length = { 10, 60.0f };
        EmtHeader::Nodes m_Lights = {};
        tp::fnd::RelPtr<EmtHeader::Curve> m_Table[kCurves] = {};
        EmtHeader::Curve m_Curves[kCurves] = {};
    } Data;

    const auto Point = [](auto& Offset, const auto& Target)
    {
        const auto Way = static_cast<int32_t>(reinterpret_cast<const uint8_t*>(&Target) - reinterpret_cast<const uint8_t*>(&Offset));
        memcpy(&Offset, &Way, sizeof(Way));
    };

    memcpy(Data.m_Header.m_Magic, "EVMT", sizeof(Data.m_Header.m_Magic));
    Data.m_Header.m_VersionMajor = 1;
    Data.m_Header.m_CurvesPerLight = kCurves;
    Data.m_Lights.m_Count = 1;
    Point(Data.m_Header.m_Length, Data.m_Length);
    Point(Data.m_Header.m_Lights, Data.m_Lights);
    Point(Data.m_Lights.m_Curves, Data.m_Table);

    for (uint32_t Index = 0; Index < kCurves; ++Index)
    {
        // No rotation; everything else is the number of its curve.
        const float Value = Index >= 5 && Index < 8 ? 0.0f : static_cast<float>(Index);
        Data.m_Curves[Index].m_Flags = EmtHeader::Curve::Constant;
        memcpy(&Data.m_Curves[Index].m_Values, &Value, sizeof(Value));
        Point(Data.m_Table[Index], Data.m_Curves[Index]);
    }

    const CEmtLightPlayer::Light Light = CEmtLightPlayer(capgras::ByteRange(&Data, sizeof(Data)), &Data.m_Header).GetLight(3.0f);
    CHECK(Light.m_Color[0] == 1.0f && Light.m_Color[2] == 3.0f && Light.m_Range == 12.0f && Light.m_Intensity == 13.0f);
    CHECK(Light.m_InnerAngle == 16.0f && Light.m_Softness == 15.0f);
    CHECK(Light.m_Matrix.GetColumn(tp::K_MATH::kTranslationColumn).m_Y == 9.0f);

    // Older files have no room for lights, and one that is cut off has none either.
    Data.m_Header.m_CurvesPerLight = kCurves - 1;
    CHECK(!CEmtLightPlayer(capgras::ByteRange(&Data, sizeof(Data)), &Data.m_Header).IsReady());
    Data.m_Header.m_CurvesPerLight = kCurves;
    CHECK(!CEmtLightPlayer(capgras::ByteRange(&Data, sizeof(Data) - 1), &Data.m_Header).IsReady());
}

/** @brief What a command about an actor says of the ball in which they dissolve. */
static void TestDissolveLines(void)
{
    struct Source
    {
        EventCutModel m_Model = {};
        EventCutModel::Dissolve m_Dissolve = {};
        char m_Name[8] = "WHO010";
    } Data;

    const auto Point = [](auto& Offset, const auto& Target)
    {
        const auto Way = static_cast<int32_t>(reinterpret_cast<const uint8_t*>(&Target) - reinterpret_cast<const uint8_t*>(&Offset));
        memcpy(&Offset, &Way, sizeof(Way));
    };

    Data.m_Model.m_Type = EventCutModel::kType;
    Data.m_Model.m_DissolveCount = 1;
    Data.m_Dissolve.m_Curve = 4;
    Data.m_Dissolve.m_Center[1] = 230.0f;
    Data.m_Dissolve.m_Look.m_FadeDistance = 25.6f;
    Data.m_Dissolve.m_bIsAbsolute = 1;
    Point(Data.m_Model.m_Model, Data.m_Name);
    Point(Data.m_Model.m_Dissolves, Data.m_Dissolve);

    EventBlock Block;
    AddEventModel(Data.m_Model, Block);
    CHECK(Block.m_Dissolves.size() == 1 && Block.m_Dissolves[0].m_Model == "who010" && Block.m_Dissolves[0].m_Curve == 4);
    CHECK(Block.m_Dissolves[0].m_bIsAbsolute && Block.m_Dissolves[0].m_Ball.m_Center[1] == 230.0f);
    CHECK(Block.m_Dissolves[0].m_Ball.m_Look.m_FadeDistance == 25.6f && Block.m_Dissolves[0].m_Ball.m_Look.m_Thresholds[0] == -1.0f);
}

/** @brief What brings the note and what skips, from a pad and from the keyboard. */
static void TestSkipInput(void)
{
    struct Row
    {
        uint32_t m_PadButtons;
        tp::hid::KeyCode m_Key;
        bool m_bHasAny;
        bool m_bSkips;
    };

    static constexpr Row kRows[] = {
        { tp::hid::PAD_START, tp::hid::KeyCode::None, true, true },
        { tp::hid::PAD_A, tp::hid::KeyCode::None, true, false },
        { tp::hid::PAD_LEFT_STICK_X, tp::hid::KeyCode::None, true, false },
        { tp::hid::PAD_LEFT_TRIGGER | tp::hid::PAD_RIGHT_THUMB, tp::hid::KeyCode::None, false, false },
        { 0, tp::hid::KeyCode::Escape, true, true },
        { 0, tp::hid::KeyCode::Space, true, false },
    };

    InputManager& Input = InputManager::GetInstance();

    for (const Row& Wanted : kRows)
    {
        tp::hid::Keyboard::KeySet Keys;
        std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads = {};
        Pads[0].m_bIsConnected = true;
        Input.Update(Keys, {}, Pads, true);
        Input.Update(Keys, {}, Pads, true);
        CHECK(!Input.GetSkipInput().m_bHasAny && !Input.GetSkipInput().m_bSkips);

        Keys.set(static_cast<size_t>(Wanted.m_Key), Wanted.m_Key != tp::hid::KeyCode::None);
        Pads[0].m_Buttons = Wanted.m_PadButtons;
        Input.Update(Keys, {}, Pads, true);
        CHECK(Input.GetSkipInput().m_bHasAny == Wanted.m_bHasAny && Input.GetSkipInput().m_bSkips == Wanted.m_bSkips);

        // Holding Start or Escape is not enough.
        Input.Update(Keys, {}, Pads, true);
        CHECK(!Input.GetSkipInput().m_bSkips);
    }

    Input.Update({}, {}, {}, false);
}

static void TestPosition(void)
{
    using Clock = CAkPositionRepository::Clock;
    using std::chrono::milliseconds;

    static constexpr AkPlayingId kEvent = 3;
    static constexpr uint32_t kRate = 48000;
    const Clock::time_point Start;

    CAkPositionRepository Positions;
    CHECK(!Positions.GetSourcePlayPosition(kEvent, true, Start));

    // Of two sounds the first counts, whatever the other one does.
    Positions.UpdatePositionInfo(kEvent, 1, { kRate, 1.0f, 2 * kRate, kRate }, Start);
    Positions.UpdatePositionInfo(kEvent, 2, { 0, 1.0f, 2 * kRate, kRate }, Start);
    CHECK(Positions.GetSourcePlayPosition(kEvent, false, Start + milliseconds(20)) == 1000);
    CHECK(Positions.GetSourcePlayPosition(kEvent, true, Start + milliseconds(20)) == 1020);
    CHECK(Positions.GetSourcePlayPosition(kEvent, true, Start + milliseconds(5000)) == 2000);
    CHECK(!Positions.GetSourcePlayPosition(kEvent + 1, true, Start));

    Positions.UpdatePositionInfo(kEvent, 1, { kRate / 2, 0.0f, 2 * kRate, kRate }, Start + milliseconds(30));
    CHECK(Positions.GetSourcePlayPosition(kEvent, true, Start + milliseconds(100)) == 500);
    Positions.RemoveSource(1);
    CHECK(Positions.GetSourcePlayPosition(kEvent, false, Start) == 0);
    Positions.RemoveSource(2);
    CHECK(!Positions.GetSourcePlayPosition(kEvent, false, Start));
}

/** @brief A file with one way for a camera: 0, 2 and 6 metres ahead at the frames 0, 60 and 120, and a scene with it. */
static std::vector<uint8_t> MakeWays(bool IsSmooth)
{
    static constexpr int32_t kFrames[] = { 0, 60, 120 };
    static constexpr float kPlaces[] = { 0.0f, 2.0f, 6.0f };
    static constexpr float kViews[] = { 40.0f, -1.0f, 60.0f };

    std::vector<uint8_t> File;

    const auto Add = [&File](const auto& Value)
    {
        const auto* const pBytes = reinterpret_cast<const uint8_t*>(&Value);
        File.insert(File.end(), pBytes, pBytes + sizeof(Value));
    };

    static constexpr int32_t kHeadSize = sizeof(CpfHeader) + 3 * sizeof(int32_t);
    static constexpr int32_t kWaySize = sizeof(CpfWay) + 3 * sizeof(CpfKey) + sizeof(int32_t);

    Add(CpfHeader{ { 'C', 'P', 'F' }, CpfHeader::kVersion, 1, 0 });
    Add(kHeadSize);
    Add(int32_t{ 1 });
    Add(kHeadSize + kWaySize);

    CpfWay Way = {};
    Way.m_Target = -1;
    Way.m_ActorNumber = -1;
    Way.m_KeyCount = 3;
    memcpy(Way.m_Name, "*NO*", sizeof("*NO*"));
    Add(Way);

    for (size_t Index = 0; Index < std::size(kFrames); ++Index)
    {
        CpfKey Key = {};
        Key.m_Axes[0][0] = Key.m_Axes[1][1] = Key.m_Axes[2][2] = 1.0f;
        Key.m_Place[2] = kPlaces[Index];
        Key.m_Frame = kFrames[Index];
        Key.m_bIsSmooth = IsSmooth ? 1 : 0;
        Key.m_Values[CpfKey::Value_FieldOfView] = kViews[Index];
        Add(Key);
    }

    Add(int32_t{ 0 });

    CpfScene Scene = { 0, 1.0f, {} };
    std::fill(std::begin(Scene.m_Ways), std::end(Scene.m_Ways), -1);
    Scene.m_Ways[0] = 0;
    Add(Scene);

    return File;
}

static void TestWays(void)
{
    static constexpr float kNoValue = 7.0f;

    const std::vector<uint8_t> Bytes = MakeWays(false);
    const PathFile File(Bytes);
    CHECK(File.GetWays().size() == 1 && File.GetScenes().size() == 1);
    CHECK(PathFile(std::span(Bytes).first(Bytes.size() - 1)).GetWays().empty());

    if (File.GetWays().empty())
    {
        return;
    }

    const auto GetAhead = [](const PathPlayer& Who) { return Who.GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn).m_Z; };

    PathPlayer Straight(File.GetWays()[0], 1.0f, false);
    CHECK(Straight.IsAtNewKey() && !Straight.IsOver() && IsNear(Straight.GetSecondsLeft(), 2.0));

    // Below 0 a value is that of the key before, and it goes evenly to the next one that has one.
    Straight.Advance(0.5f);
    CHECK(!Straight.IsAtNewKey() && IsNear(GetAhead(Straight), 1.0));
    CHECK(IsNear(Straight.GetValue(CpfKey::Value_FieldOfView, kNoValue), 40.0));
    Straight.Advance(1.0f);
    CHECK(Straight.IsAtNewKey() && IsNear(GetAhead(Straight), 4.0));
    CHECK(IsNear(Straight.GetValue(CpfKey::Value_FieldOfView, kNoValue), 50.0));

    // At its end it stays, or begins again; with half the speed it has gone half as far.
    Straight.Advance(1.0f);
    CHECK(Straight.IsOver() && IsNear(GetAhead(Straight), 6.0));
    PathPlayer Again(File.GetWays()[0], 0.5f, true);
    Again.Advance(1.0f);
    CHECK(IsNear(GetAhead(Again), 1.0));
    Again.Advance(4.0f);
    CHECK(!Again.IsOver() && IsNear(GetAhead(Again), 1.0));

    // Along the curve it goes evenly, too.
    const PathFile Curved(MakeWays(true));
    PathPlayer Smooth(Curved.GetWays()[0], 1.0f, false);
    Smooth.Advance(1.5f);
    CHECK(std::abs(GetAhead(Smooth) - 4.0f) < 0.01f);
}

/** @brief What a line tells an actor, and the curves in files of their own: how fast a scene goes, and how strong a blur is. */
static void TestMessagesAndCurves(void)
{
    static constexpr std::string_view kLines = "$\r\n"
                                               "CAMERA=Some_cam.emt,0,60\r\n"
                                               "OBJ_MESSAGE=somebody,1,85,1012,74,7\r\n"
                                               "TIME_CURVE=slow_down.crv,0,54\r\n"
                                               "CAMERA_BLUR_CURVE=a_blur.crv,10,220\r\n"
                                               "APP_VALUE_CURVE=some_hand,2,fainter.crv,8,670\r\n"
                                               "$\r\n";

    const EventSceneText Scene = ReadEventSceneText(GetBytes(kLines));
    CHECK(Scene.m_Cuts.size() == 1 && Scene.m_UnbuiltLines.empty());

    if (Scene.m_Cuts.size() != 1)
    {
        return;
    }

    const EventBlock& Cut = Scene.m_Cuts[0];
    CHECK(Cut.m_Messages.size() == 1 && Cut.m_Messages[0].IsFor("somebody", 1) && Cut.m_Messages[0].m_Frame == 85.0f);
    CHECK(Cut.m_Messages[0].m_Message == 1012 && Cut.m_Messages[0].m_Value == 74 && Cut.m_Messages[0].m_Count == 7);
    CHECK(Cut.m_CurveLines.size() == 3 && Cut.m_CurveLines[0].m_Kind == EventCurveLine::Kind::Time);
    CHECK(Cut.m_CurveLines[0].m_File == "slow_down" && Cut.m_CurveLines[0].IsAt(54.0f) && !Cut.m_CurveLines[0].IsAt(54.1f));
    CHECK(Cut.m_CurveLines[1].m_Kind == EventCurveLine::Kind::CameraBlur && !Cut.m_CurveLines[1].IsAt(9.0f));
    CHECK(Cut.m_CurveLines[2].m_Kind == EventCurveLine::Kind::ColorAlpha && Cut.m_CurveLines[2].m_Actor.IsFor("some_hand", 2));
    CHECK(Cut.m_CurveLines[2].m_File == "fainter" && Cut.m_CurveLines[2].IsAt(8.0f) && !Cut.m_CurveLines[2].IsAt(7.0f));

    // A curve whose first frame is that of the scene.
    struct
    {
        EventCurveFile m_Head;
        EventCurveFile::Point m_Points[3];
    } const Curve = { { EventCurveFile::kMagic, 0x1000, 0, 100.0f, 130.0f, 2.0f, 0.0f, 3 },
                      { { 100.0f, 1.0f }, { 110.0f, 1.0f }, { 130.0f, 0.5f } } };

    const std::span<const uint8_t> File(reinterpret_cast<const uint8_t*>(&Curve), sizeof(Curve));
    CHECK(EventCurveFile::GetValue(File, 5.0f) == 1.0f && EventCurveFile::GetValue(File, 20.0f) == 0.75f);
    CHECK(EventCurveFile::GetValue(File, -5.0f) == 1.0f && EventCurveFile::GetValue(File, 90.0f) == 0.5f);
    CHECK(!EventCurveFile::GetValue(File.first(sizeof(Curve) - 1), 5.0f) && !EventCurveFile::GetValue({}, 0.0f));
}

int main(void)
{
    TestText();
    TestMessagesAndCurves();
    TestCamera();
    TestClock();
    TestPast();
    TestLists();
    TestBlurLines();
    TestScreenEffects();
    TestLightPath();
    TestDissolveLines();
    TestLights();
    TestSkipInput();
    TestPosition();
    TestWays();

    printf("scene_tests: %d failures\n", s_Failures);

    return s_Failures;
}
