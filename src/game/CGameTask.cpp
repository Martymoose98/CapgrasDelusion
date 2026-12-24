#include "game/CGameTask.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/ActionMarkers.h"
#include "game/ActionTargetMarkers.h"
#include "game/ActionTargets.h"
#include "game/ActorMan.h"
#include "game/ActorRanges.h"
#include "game/AppDecalManager.h"
#include "game/AssetManager.h"
#include "game/BattleStatus.h"
#include "game/BgManager.h"
#include "game/CAudioMan.h"
#include "game/CEventMan.h"
#include "game/CLightMan.h"
#include "game/CSaveDataMan.h"
#include "game/CPlayerParam.h"
#include "game/CurveManager.h"
#include "game/CScriptMan.h"
#include "game/CSnowCamera.h"
#include "game/CameraDither.h"
#include "game/CameraShaker.h"
#include "game/CompanionMan.h"
#include "game/CrisisPicture.h"
#include "game/BulletMan.h"
#include "game/DamageMan.h"
#include "game/DoorInterlude.h"
#include "game/DropItems.h"
#include "game/EnemySpec.h"
#include "game/EnvironmentAreas.h"
#include "game/FlagPoints.h"
#include "game/FootStepPrinter.h"
#include "game/GameDifficult.h"
#include "game/GameMenus.h"
#include "game/GameProgress.h"
#include "game/GameSpeed.h"
#include "game/GroundMaterials.h"
#include "game/HitBlood.h"
#include "game/HitStop.h"
#include "game/InputManager.h"
#include "game/PhysicsBoneManager.h"
#include "game/LevelCameras.h"
#include "game/MapPaths.h"
#include "game/PadShakes.h"
#include "game/PartnerSwitch.h"
#include "game/PlayableManager.h"
#include "game/ScreenEffects.h"
#include "game/ScriptPathScenes.h"
#include "game/ScriptSounds.h"
#include "game/ScriptEffects.h"
#include "game/ShineAreas.h"
#include "game/SkipMan.h"
#include "game/SnowEffectMan.h"
#include "game/TargetMarker.h"
#include "game/StageEnvironmentManager.h"
#include "game/StageWind.h"
#include "game/StateMessages.h"
#include "game/WeaponMan.h"
#include "game/WindAreaSettingMan.h"
#include "libtp/fwk/ResourceManager.h"

static constexpr int32_t kFirstEntrance = 1; // 0x140414AE0: also for 0

CGameTask& CGameTask::GetInstance(void)
{
    static CGameTask s_Instance;

    return s_Instance;
}

void CGameTask::LoadMap(const char* Name, std::optional<int32_t> Entrance)
{
    m_Entrance = Entrance;
    m_NextMapName = std::string(Name != nullptr ? Name : "").substr(0, kMaxNameLength);
    m_bHasFailed = false;
}

/** @brief Those that stay for good and that a map cannot begin without. */
static bool AreFilesLoading(void)
{
    return StageEnvironmentManager::GetInstance().IsLoading() || snow::WindAreaSettingMan::GetInstance().IsLoading() ||
           snow::app_physics_bone_manager::GetInstance().IsLoading() || CSnowCamera::GetInstance().AreFilesLoading() ||
           camera_shaker::GetInstance().AreFilesLoading() || ActorMan::GetInstance().GetMovement().AreFilesLoading() ||
           WeaponMan::GetInstance().AreFilesLoading() || CompanionMan::GetInstance().IsLoading() || FlagPoints::GetInstance().IsLoading();
}

/** @brief A map that is shown without phases has its level's name, in small letters; that of its script is the same in capitals. Ours. */
static std::string ToScriptName(const std::string& MapName)
{
    std::string Name = MapName;
    std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(toupper(Letter)); });

    return Name;
}

void CGameTask::Update(float DeltaSeconds)
{
    BgManager& Background = BgManager::GetInstance();
    snow::PlayableManager& Players = snow::PlayableManager::GetInstance();

    switch (m_Step)
    {
    case Step::Start:
        capgras::NotBuilt(0x140711270, "what the game loads once: captions, windows, the companions' models");
        capgras::NotBuilt(0x14070EF30, "the start of the managers of actors, bullets, enemies and curves");
        Background.ClearProhibitedLayers();
        m_Step = Step::MapNamed;

        [[fallthrough]];

    case Step::MapNamed:
        if (!m_NextMapName)
        {
            break;
        }

        // 0x140711660. Four scripts name no level, those that show only texts. Retail looks for it all the same (read) and does without
        // (inferred).
        m_MapName = *std::exchange(m_NextMapName, std::nullopt);
        m_MapWatch.Restart();
        m_LoadedBefore = tp::fwk::ResourceManager::GetInstance().GetLoader().GetTimes();
        m_bIsEndRequested = false;

        if (!m_MapName.empty())
        {
            Background.Load(m_MapName.c_str());
        }

        StageEnvironmentManager::GetInstance().LoadFiles();
        snow::WindAreaSettingMan::GetInstance().LoadFiles();
        snow::app_physics_bone_manager::GetInstance().LoadFiles();

        if (m_Entrance)
        {
            snow::PlayableManager::GetInstance().LoadFiles();
            snow::GameDifficult::GetInstance().LoadFiles();
            CSnowCamera::GetInstance().LoadFiles();
            camera_shaker::GetInstance().LoadFiles();
            snow::PadShakes::GetInstance().LoadFiles();
            snow::CameraDitherFile::GetInstance().LoadFiles();
            ActorMan::GetInstance().GetMovement().LoadFiles();
            snow::GroundMaterials::GetInstance().LoadFiles();
            snow::FootStepPrinter::GetInstance().LoadFiles();
            snow::ModelRimFlashFile::GetInstance().LoadFiles();
            snow::CurveManager::GetInstance().LoadFiles();
            snow::CrisisPicture::GetInstance().LoadFiles();
            AppDecalManager::GetInstance().LoadFiles();
            snow::HitBlood::GetInstance().LoadFiles();
            DropItems::GetInstance().LoadFiles();
            snow::EnemySpecs::GetInstance().LoadFiles();
            WeaponMan::GetInstance().LoadFiles();
            BulletMan::GetInstance().LoadFiles();
            CompanionMan::GetInstance().Load();
            FlagPoints::GetInstance().LoadFiles();

            if (!CScriptMan::GetInstance().IsRunningPhases())
            {
                CScriptMan::GetInstance().Load(CScriptMan::FindName(m_MapName).c_str());
                CScriptMan::GetInstance().Load(ToScriptName(m_MapName).c_str());
            }
        }

        MapPaths::GetInstance().LoadFiles();
        ScriptPathScenes::GetInstance().LoadFiles(m_MapName);

        capgras::NotBuilt(0x1400720C0, "AppSceneEnvironmentManager's part of loading a map: sky and clouds");
        m_Step = Step::LevelLoaded;

        break;

    case Step::LevelLoaded:
        if (Background.HasFailed())
        {
            capgras::Log("there is no map called %s", m_MapName.c_str());
            m_bHasFailed = true;
            ReleaseMap();
        }
        else if ((m_MapName.empty() || Background.IsLevelReady()) && !AreFilesLoading() && !Players.AreFilesLoading() &&
                 !snow::GameDifficult::GetInstance().AreFilesLoading())
        {
            // 0x140711460
            m_LevelSeconds = m_MapWatch.GetSeconds();
            if (!m_MapName.empty())
            {
                if (!StageEnvironmentManager::GetInstance().SetStageOfMap(m_MapName.c_str()))
                {
                    capgras::Log("%s: there are no surroundings", m_MapName.c_str());
                }

                if (!snow::WindAreaSettingMan::GetInstance().SetStageOfMap(m_MapName.c_str()))
                {
                    capgras::Log("%s: there is no wind", m_MapName.c_str());
                }

                Background.CreateFromLevel();
                SnowEffectMan::GetInstance().Load(m_MapName.c_str());
                LevelCameras::GetInstance().Load(m_MapName.c_str());
            }

            capgras::NotBuilt(0x1403F5130, "making scene nodes of CLightMan's lights");
            capgras::NotBuilt(0x14041AEF0, "CScriptMan's part of loading a map: objects and effects");

            if (m_Entrance)
            {
                ChoosePlayer();
                Players.LoadPlayer();
                WeaponMan::GetInstance().Load();
                SnowEffectMan::GetInstance().LoadCommon();
            }

            m_Step = Step::MeshesLoaded;
        }

        break;

    case Step::MeshesLoaded:
        // Where retail waits for the meshes was not seen; it does without those that are not there.
        if (!Background.IsLoading() && !Players.IsLoading() && !CScriptMan::GetInstance().IsLoading() &&
            !SnowEffectMan::GetInstance().IsLoading() && !LevelCameras::GetInstance().IsLoading() &&
            !MapPaths::GetInstance().IsLoading() && !ScriptPathScenes::GetInstance().IsLoading() && !WeaponMan::GetInstance().IsLoading())
        {
            m_FilesSeconds = m_MapWatch.GetSeconds();
            BeginMap();
            ReportTimes();
            m_Step = Step::MapLeft;
        }

        break;

    case Step::MapLeft:
        capgras::NotBuilt(0x14070D9B0, "CGameTask::Update: all of a frame of the game but its actors");

        m_LeverInput = m_PlayerInput;

        // Whatever is paused, the player's hands are tied: a talk or a scene, for one. 0x1406BCB40 (read); that the camera's are too is
        // inferred.
        if (CScriptMan::GetInstance().GetPause() != 0 || CEventMan::GetInstance().IsRunning())
        {
            m_PlayerInput = {};
        }

        // Ours. What the player uses is for the player: a door, a talk, the mail box.
        if (m_PlayerInput.m_bUsePressed && (ActionTargets::GetInstance().GetCurrent() != nullptr || FlagPoints::GetInstance().FindUsable()))
        {
            snow::PartnerSwitch::GetInstance().Return();
        }

        if (m_PlayerInput.m_bSwitchPressed)
        {
            snow::PartnerSwitch::GetInstance().Ask();
        }

        snow::PartnerSwitch::GetInstance().Update(DeltaSeconds);
        Players.SetInput(m_PlayerInput, DeltaSeconds);
        FlagPoints::GetInstance().Update(DeltaSeconds);

        // Retail's player does this in 0x1406B3280 (read), and not while it does something that must not be interrupted: 0x1406BE240.
        if (const bool Uses = m_PlayerInput.m_bUsePressed && (Players.GetPlayer() == nullptr || Players.GetPlayer()->HasFreeHands());
            Uses && UseMailBox())
        {
            capgras::Log("the player opens the mail box");
        }
        else if (Uses && ActionTargets::GetInstance().Press(Players.GetPlayer()))
        {
            capgras::Log("the player uses what is there");
        }

        GameMenus::GetInstance().UpdateShop();
        GameMenus::GetInstance().UpdateRecord();
        GameMenus::GetInstance().UpdateLargeMap(InputManager::GetInstance().GetMenuInput());
        GameMenus::GetInstance().UpdateHome(InputManager::GetInstance().GetMenuInput(), InputManager::GetInstance().IsWindowActive(),
                                            DeltaSeconds);
        SkipMan::GetInstance().Update(DeltaSeconds, InputManager::GetInstance().GetSkipInput());

        // Under the player's own menus everything stands still. Not whenever all are paused: a script does that, too, before a map ends.
        if (GameMenus::GetInstance().IsPlayersMenuOpen())
        {
            break;
        }

        // Everything else goes by the clock of the scene while there is one.
        DeltaSeconds = CEventMan::GetInstance().Execute(DeltaSeconds);

        DoorInterlude::GetInstance().Update(DeltaSeconds, InputManager::GetInstance().GetMenuInput().IsDecidePressed());
        UpdateFight(DeltaSeconds);
        ActionTargetMarkers::GetInstance().Update(DeltaSeconds,
                                                  CScriptMan::GetInstance().GetPause() != 0 || CEventMan::GetInstance().IsRunning());
        SnowEffectMan::GetInstance().Update(DeltaSeconds * ScriptPathScenes::GetInstance().GetTimeSpeed());
        snow::HitBlood::GetInstance().Update(DeltaSeconds);
        DropItems::GetInstance().Update(DeltaSeconds);
        AppDecalManager::GetInstance().Update(DeltaSeconds);
        ScriptSounds::GetInstance().Update(CAudioMan::GetInstance().GetListenerPosition());

        if (m_bIsEndRequested)
        {
            ReleaseMap();
        }

        break;

    case Step::MapReleased:
        m_Step = Step::MapNamed;
        break;
    }
}

void CGameTask::ReportTimes(void) const
{
    static constexpr double kMegabyte = 1024.0 * 1024.0;

    const tp::res::LoadTimes Times = tp::fwk::ResourceManager::GetInstance().GetLoader().GetTimes() - m_LoadedBefore;

    capgras::Log("%s: its level was there after %.2f s, all files after %.2f s, and it was put together in %.2f s", m_MapName.c_str(),
                 m_LevelSeconds, m_FilesSeconds, m_MapWatch.GetSeconds() - m_FilesSeconds);
    capgras::Log("%u files of %.0f MB: %.2f s of reading %.0f MB, %.2f s of unpacking, %.2f s of taking apart, %.2f s of setting up",
                 Times.m_PackCount, static_cast<double>(Times.m_Bytes) / kMegabyte, Times.m_ReadSeconds,
                 static_cast<double>(Times.m_StoredBytes) / kMegabyte, Times.m_UnpackSeconds, Times.m_CreateSeconds, Times.m_SetupSeconds);
}

/** @brief A mail box in reach opens the menu for saving: 0x1403B92E0, which retail's target calls, and 0x1406CC420 (read). */
bool CGameTask::UseMailBox(void)
{
    FlagPoints& Points = FlagPoints::GetInstance();
    const std::optional<int32_t> SavePoint = Points.FindUsable();

    if (SavePoint)
    {
        CSaveDataMan::GetInstance().BeginSave(*SavePoint);
        Points.Rest();
    }

    return SavePoint.has_value();
}

/**
 * @brief Who is played, by the number that the scripts write into the save, and in which clothes. 0x1403B0540 and 0x1403B04A0 (read); in
 * 0x14070F8A0. A map without its script keeps whom the viewer has.
 */
void CGameTask::ChoosePlayer(void) const
{
    static constexpr const char* kNames[] = { "nierB", "nierT", "nierY", "nierF", "kaineE" }; // 0x140B892A0
    static constexpr size_t kModern = 1;
    static constexpr size_t kFather = 3;
    static constexpr size_t kKaine = 4;
    static constexpr char kFatherScripts = 'X'; // the first letter of their names
    static constexpr int32_t kYearsLaterFlags[] = { 556, 918 };

    if (m_bKeepsPlayer || !CScriptMan::GetInstance().IsRunningPhases())
    {
        return;
    }

    const GameProgress& Progress = GameProgress::GetInstance();
    const bool IsFather = CScriptMan::GetInstance().GetPhaseName()[0] == kFatherScripts;
    const auto Wanted = static_cast<size_t>(Progress.GetData().m_PlayerModel);
    const size_t Number = IsFather ? kFather : Wanted < std::size(kNames) ? Wanted : 0;
    size_t Wardrobe = 0;

    if (Number == kKaine)
    {
        Wardrobe = 2;
    }
    else if (std::any_of(std::begin(kYearsLaterFlags), std::end(kYearsLaterFlags),
                         [&Progress](int32_t Flag) { return Progress.IsFlagOn(GameProgress::Set::Game, Flag); }))
    {
        Wardrobe = 1;
    }

    const bool HasOneSuit = IsFather || Number == kModern;
    snow::PlayableManager::GetInstance().Choose(kNames[Number],
                                                HasOneSuit ? 0 : CScriptMan::GetInstance().GetSettings().m_Clothes[Wardrobe]);
}

/** @brief The parts of 0x14070F310 and 0x14070FDE0 (read) that have to do with the level. */
void CGameTask::BeginMap(void)
{
    capgras::NotBuilt(0x1400F19B0, "putting the level's meshes into the scene, each with its part of Enlighten's light");
    BgManager::GetInstance().CreateLocalSkyLights();
    capgras::NotBuilt(0x14070F310, "cameras and characters at the start of a map");

    BgManager::GetInstance().PlaceCollision();
    CLightMan::GetInstance().SetAllGroupsOn();
    SkipMan::GetInstance().SetAllowed(true);
    SnowEffectMan::GetInstance().StartUngrouped();
    snow::FootStepPrinter::GetInstance().StartMap();

    if (m_Entrance)
    {
        ActorMan::GetInstance().GetMovement().BeginMap(m_MapName);
        FlagPoints::GetInstance().BeginMap(m_MapName);
        PlacePlayer();
    }

    // 0x140415710 (read): the level's sounds, then the script goes on.
    CAudioMan::GetInstance().BeginMap();
    MapPaths::GetInstance().BeginMap(m_MapName);
}

/** @brief What 0x14070F310, 0x140414AE0 and 0x14070FDE0 (read) do for the player. */
void CGameTask::PlacePlayer(void)
{
    snow::PlayableManager& Players = snow::PlayableManager::GetInstance();
    CScriptMan& Scripts = CScriptMan::GetInstance();

    if (!Scripts.IsRunningPhases())
    {
        Scripts.OpenTables();
    }

    if (!Players.CreatePlayer())
    {
        capgras::Log("there is no player");
        return;
    }

    tp::K_MATH::CMatrix Place;

    if (const std::optional<tp::K_MATH::CMatrix> MailBox = FlagPoints::GetInstance().FindPlayerPlace(*m_Entrance))
    {
        Place = *MailBox;
    }
    else if (!Scripts.FindPoint(std::max(*m_Entrance, kFirstEntrance), Place))
    {
        capgras::Log("%s has no entrance %d", m_MapName.c_str(), *m_Entrance);
    }

    Players.GetPlayer()->PlaceAt(Place, true);
    Players.Begin();
    CompanionMan::GetInstance().BeginMap(*Players.GetPlayer());

    const tp::K_MATH::CVector Begin = Players.GetPlayer()->GetPosition();
    capgras::Log("the player begins at %.1f, %.1f, %.1f", Begin.m_X, Begin.m_Y, Begin.m_Z);

    CSnowCamera& Camera = CSnowCamera::GetInstance();
    Camera.Follow(*Players.GetPlayer(), Players.GetPlayer()->GetPlayerNumber() == snow::PlayerSeed::kBoy);
    CameraManager::GetInstance().Add(Camera);
    CameraManager::GetInstance().SetActive(Camera);
    CameraManager::GetInstance().Update(0.0f);
}

/** @brief At the end of 0x14070D9B0 (read), where retail names it UpdateGameCamera. */
void CGameTask::UpdateCamera(float DeltaSeconds)
{
    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        static constexpr uint8_t kFirstFixedView = 2; // of the shooting modes, and 3

        CSnowCamera& Camera = CSnowCamera::GetInstance();
        Camera.SetInput(m_PlayerInput);
        LevelCameras::GetInstance().Update();

        // 0x140339750 and 0x140339830 (read). Not built: the switch for a view from above, 0x14435AED0.
        const StickInput Hands = pPlayer->IsLockedOn() ? StickInput() : CameraLever::GetHands(m_LeverInput, DeltaSeconds);
        const bool HasLever = pPlayer->GetShootingMode() < kFirstFixedView;
        CameraManager::GetInstance().SetHands(HasLever ? std::optional(Hands) : std::nullopt, Camera.GetLeverRange());
    }

    CameraManager::GetInstance().Update(DeltaSeconds);
    ScriptEffects::GetInstance().FollowCamera();
}

/** @brief Actors and camera, whose time a blow that has met stops or slows. Part of 0x14070D9B0 (read). */
void CGameTask::UpdateFight(float DeltaSeconds)
{
    if (snow::PlayableManager::GetInstance().GetPlayer() != nullptr)
    {
        const CPlayerParam& Numbers = CPlayerParam::GetPlayed();
        const auto Most = static_cast<float>(std::max(Numbers.GetMaxLife(), 1));
        snow::CrisisPicture::GetInstance().Update(DeltaSeconds, static_cast<float>(Numbers.GetLife()) / Most);
    }

    snow::HitStop& Stop = snow::HitStop::GetInstance();
    const float Rate = Stop.GetRate();
    Stop.Update(DeltaSeconds);

    if (Rate <= 0.0f)
    {
        return;
    }

    // A scene along a path slows down everything but the camera, which has a clock of its own (0x144B1D3E4, read).
    ScriptPathScenes& PathScenes = ScriptPathScenes::GetInstance();
    snow::GameSpeed& Speed = snow::GameSpeed::GetInstance(); // and so does an action
    const float Slowed = DeltaSeconds * Rate * PathScenes.GetTimeSpeed() * Speed.GetRate();
    Speed.Update(DeltaSeconds);

    if ((CScriptMan::GetInstance().GetPause() & (CScriptMan::Pause_Fight | CScriptMan::Pause_World)) == 0)
    {
        PathScenes.Update(Slowed);
    }

    const snow::PlayableManager& Players = snow::PlayableManager::GetInstance();

    snow::BattleStatus::GetInstance().Update(Players.FindBattleSetting(), Players.GetPlayer(), Slowed);

    if ((CScriptMan::GetInstance().GetPause() & (CScriptMan::Pause_Fight | CScriptMan::Pause_World)) == 0)
    {
        ShineAreas::GetInstance().Update(Slowed);
    }

    UpdateActors(Slowed);
    UpdateCamera(DeltaSeconds * Rate);
}

void CGameTask::UpdateActors(float DeltaSeconds)
{
    ActorMan& Actors = ActorMan::GetInstance();
    snow::PlayableManager& Players = snow::PlayableManager::GetInstance();

    snow::WindAreaSettingMan::GetInstance().Update(DeltaSeconds);
    DamageMan::GetInstance().Clear();
    Actors.DeleteRemoved();

    // Behind an information window, for one, everybody stands still, but for those who act in a scene.
    if ((CScriptMan::GetInstance().GetPause() & CScriptMan::Pause_Fight) != 0)
    {
        if (CEventMan::GetInstance().IsRunning())
        {
            Players.UpdateModel(DeltaSeconds);
            Actors.Update(DeltaSeconds);
        }

        return;
    }

    StateMessages::GetInstance().Update(DeltaSeconds);
    ActorRanges::GetInstance().Update(); // 0x1402AB2E0 does both
    Actors.PrepareExecute(DeltaSeconds);
    Players.Update(DeltaSeconds);
    Players.UpdateModel(DeltaSeconds);
    snow::PartnerSwitch::GetInstance().UpdateBuddy(DeltaSeconds);
    snow::FootStepPrinter::GetInstance().Update(DeltaSeconds);
    Actors.Execute(DeltaSeconds);
    BulletMan::GetInstance().Execute(DeltaSeconds);
    DamageMan::GetInstance().Execute();
    Actors.Update(DeltaSeconds);
    ActionMarkers::GetInstance().Update(DeltaSeconds);
    StageWind::GetInstance().Update(DeltaSeconds);

    for (const std::unique_ptr<CActor>& Actor : Actors.GetActors())
    {
        Actor->UpdateEffects();
        Actor->UpdateSound();
    }

    if (snow::ActorPlayable* const pPlayer = Players.GetPlayer())
    {
        pPlayer->UpdateEffects();
        pPlayer->UpdateSound();
    }

    if (snow::ActorWhiteBook* const pBook = Players.GetBook())
    {
        pBook->UpdateEffects();
    }
}

void CGameTask::Draw(void)
{
    snow::PlayableManager::GetInstance().Draw();
    snow::PartnerSwitch::GetInstance().Draw();
    ActorMan::GetInstance().Draw();
}

/** @brief The part of 0x1407103A0 (read) that has to do with the level. */
void CGameTask::ReleaseMap(void)
{
    CEventMan::GetInstance().Release(0);
    ScriptPathScenes::GetInstance().StopAll();
    FlagPoints::GetInstance().EndMap();
    ScriptSounds::GetInstance().EndMap();
    MapPaths::GetInstance().EndMap();
    CAudioMan::GetInstance().EndMap();

    // Retail keeps the player for the next map unless somebody else is played there.
    snow::PartnerSwitch::GetInstance().EndMap();
    snow::PlayableManager::GetInstance().RemovePlayer();
    CameraManager::GetInstance().Remove(CSnowCamera::GetInstance());
    StateMessages::GetInstance().Clear();
    BulletMan::GetInstance().Clear();
    DamageMan::GetInstance().Clear();
    DoorInterlude::GetInstance().Clear();
    snow::HitStop::GetInstance().Clear();
    CPlayerParam::SetLevelCap(CPlayerParam::kNoCap);
    snow::CrisisPicture::GetInstance().SetShown(true);
    TargetMarker::GetInstance().SetShown(true);
    snow::ScreenEffects::GetInstance().Reset();
    snow::GameSpeed::GetInstance().End(snow::GameSpeed::Until::State);
    snow::GameSpeed::GetInstance().SetLastingRate(1.0f); // ours: with the map, if its script forgets it
    CameraManager::GetInstance().SetCollides(true);      // and so are these two
    CameraManager::GetInstance().SetSecondsWithoutWalls(0.0f);
    snow::BattleStatus::GetInstance().Clear();
    ShineAreas::GetInstance().Clear();
    LevelCameras::GetInstance().Unload();
    CameraManager::GetInstance().GetShakes().StopAll(); // in 0x140346320 (read); that it is called here is inferred
    CompanionMan::GetInstance().EndMap();
    ActionMarkers::GetInstance().Clear();
    ActorMan::GetInstance().DeleteAll();
    CScriptMan::GetInstance().Unload();
    CollisionWorld::GetInstance().RemoveAll();
    CLightMan::GetInstance().Clear();
    StageWind::GetInstance().Clear();
    EnvironmentAreas::GetInstance().Clear();
    ActionTargetMarkers::GetInstance().Clear();
    SnowEffectMan::GetInstance().Clear();
    snow::HitBlood::GetInstance().Clear();
    DropItems::GetInstance().Clear();
    AppDecalManager::GetInstance().Clear();
    snow::FootStepPrinter::GetInstance().EndMap();
    snow::GroundMaterials::GetInstance().EndMap();
    BgManager::GetInstance().Unload();
    AssetManager::GetInstance().ReleaseMap();

    m_MapName.clear();
    m_bIsSideView = false; // ours: nothing was seen to do it in retail but the scripts, which mostly do
    m_bIsEndRequested = false;
    m_Step = Step::MapReleased;
}
