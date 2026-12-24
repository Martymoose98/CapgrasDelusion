#include "game/CEventMan.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <utility>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/ActorWhiteBook.h"
#include "game/AssetManager.h"
#include "game/BgManager.h"
#include "game/CCamera.h"
#include "game/CCaptionText.h"
#include "game/CLightMan.h"
#include "game/CPathCamera.h"
#include "game/CSnowCamera.h"
#include "game/EventBlurs.h"
#include "game/EventCards.h"
#include "game/EventSceneLists.h"
#include "game/PadShakes.h"
#include "game/PartnerSwitch.h"
#include "game/PlayableManager.h"
#include "game/ScreenEffects.h"
#include "game/ScreenFade.h"
#include "game/ScriptSounds.h"
#include "game/SkipMan.h"
#include "game/SnowEffectMan.h"
#include "game/StageEnvironmentManager.h"
#include "game/WindAreaSettingMan.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResActionCommand.h"
#include "libtp/res/ResFile.h"

using tp::effect_lib::CEmtCameraPlayer;
using tp::effect_lib::EmtHeader;

static constexpr float kFramesPerSecond = 60.0f;
static constexpr float kSecondsPerFrame = 1.0f / kFramesPerSecond; // 0x140ABDC14

static std::string MakeLower(std::string Text)
{
    std::transform(Text.begin(), Text.end(), Text.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Text;
}

CEventMan& CEventMan::GetInstance(void)
{
    static CEventMan s_Instance;

    return s_Instance;
}

// ---- Loading ----------------------------------------------------------------------------------------------------------------------------

void CEventMan::Load(const char* pName)
{
    ReleaseNow();
    m_Name = pName;
    m_SoundName.clear();

    if (m_bIsOff)
    {
        m_LoadStep = LoadStep::Failed;
        return;
    }

    SnowEffectMan::GetInstance().LoadPack(pName);

    const std::string Pack = MakeLower("snow/event/" + m_Name + "/event_scrl");
    m_TextPack = AssetManager::GetInstance().Load(AssetManager::Owner::EventScene, Pack.c_str());
    m_LoadStep = m_TextPack ? LoadStep::Text : LoadStep::Failed;
}

void CEventMan::LoadParts(void)
{
    const auto* const pText = dynamic_cast<const tp::res::ResFile*>(m_TextPack->Find(tp::fnd::HashTextPtr("event.scrl")));

    // The newer ones have only lists of commands.
    m_Text = pText != nullptr ? ReadEventSceneText(pText->GetHeader()) : ReadEventSceneLists(*m_TextPack);

    for (const std::string& Key : m_Text.m_UnbuiltLines)
    {
        capgras::Log("%s has lines %s, which are not built", m_Name.c_str(), Key.c_str());
    }

    m_Curves.Set(&*m_TextPack);
    ReadLists();

    const std::string Folder = MakeLower("snow/event/" + m_Name + "/");
    m_Actors.Load(Folder, m_Text);
    m_Effects.Load(Folder);
    m_Lights.Load(Folder);
    EventCards::GetInstance().Load(m_Name);

    for (const EventBlock& Cut : m_Text.m_Cuts)
    {
        const std::string Pack = MakeLower("snow/event/" + m_Name + "/" + Cut.m_Camera.m_File + "_emtl");
        m_CameraPacks.try_emplace(Cut.m_Camera.m_File, AssetManager::GetInstance().Load(AssetManager::Owner::EventScene, Pack.c_str()));
    }

    const auto LoadCurves = [this](const EventBlock& Block)
    {
        for (const EventCurveLine& Line : Block.m_CurveLines)
        {
            const std::string Pack = MakeLower("snow/event/" + m_Name + "/" + Line.m_File + "_crvl");
            m_CurvePacks.try_emplace(Line.m_File, AssetManager::GetInstance().Load(AssetManager::Owner::EventScene, Pack.c_str()));
        }
    };

    LoadCurves(m_Text.m_Scene);
    std::ranges::for_each(m_Text.m_Cuts, LoadCurves);

    if (!StageEnvironmentManager::GetInstance().AddEventStage(m_Name.c_str()))
    {
        capgras::Log("%s: there are no surroundings", m_Name.c_str());
    }

    snow::WindAreaSettingMan::GetInstance().AddEventStage(m_Name.c_str());
}

/** @brief The animation is the only file of its PACK, whatever its name. */
std::map<std::string, CEmtCameraPlayer> CEventMan::FindCameras(void) const
{
    std::map<std::string, CEmtCameraPlayer> Cameras;

    for (const auto& [Name, Pack] : m_CameraPacks)
    {
        const tp::res::ResFile* pFile = nullptr;

        for (size_t Index = 0; Pack && Pack->IsReady() && pFile == nullptr && Index < Pack->GetResources().size(); ++Index)
        {
            pFile = dynamic_cast<const tp::res::ResFile*>(Pack->GetResources()[Index].get());
        }

        if (pFile == nullptr)
        {
            capgras::Log("%s: there is no camera %s", m_Name.c_str(), Name.c_str());
            continue;
        }

        const std::span<const uint8_t> File = pFile->GetHeader();
        const auto* const pHeader = reinterpret_cast<const EmtHeader*>(File.data());
        Cameras.insert_or_assign(Name, CEmtCameraPlayer(capgras::ByteRange(File.data(), File.size()), pHeader));
    }

    return Cameras;
}

void CEventMan::SetScene(EventSceneText Text, std::map<std::string, CEmtCameraPlayer> Cameras)
{
    m_Text = std::move(Text);
    m_Cameras = std::move(Cameras);
    m_LoadStep = !m_Text.m_Cuts.empty() ? LoadStep::Done : LoadStep::Failed;
    m_Effects.Open();
    m_Lights.Open();
    EventCards::GetInstance().Create();
    capgras::Log("%s: %zu cuts, %.2f s", m_Name.c_str(), m_Text.m_Cuts.size(), m_Text.m_Length);
}

void CEventMan::UpdateLoading(void)
{
    if (m_LoadStep == LoadStep::Text && !m_TextPack->IsLoading())
    {
        m_LoadStep = m_TextPack->IsReady() ? LoadStep::Parts : LoadStep::Failed;

        if (m_LoadStep == LoadStep::Parts)
        {
            LoadParts();
        }
    }

    if (m_LoadStep == LoadStep::Parts && !AssetManager::GetInstance().IsLoading(AssetManager::Owner::EventScene) &&
        !SnowEffectMan::GetInstance().IsLoading())
    {
        SetScene(std::move(m_Text), FindCameras());
    }
}

// ---- The beginning ----------------------------------------------------------------------------------------------------------------------

void CEventMan::SetCamera(const EventBlock& Cut)
{
    CPathCamera& Camera = CPathCamera::GetInstance();
    const auto Path = m_Cameras.find(Cut.m_Camera.m_File);

    if (Path == m_Cameras.end() || !Camera.SetPath(Path->second))
    {
        capgras::Log("%s: cut %d has no camera", m_Name.c_str(), m_Cut + 1);
    }

    Camera.SetPlace(Cut.m_Camera.m_Place.GetMatrix());
    Camera.Start(static_cast<float>(Cut.m_Camera.m_Start), static_cast<float>(Cut.m_Camera.m_Start + Cut.m_Camera.m_Length));
}

/** @brief 0x14039C2E0 (read), as far as it is built. */
void CEventMan::BeginBlock(const EventBlock& Block)
{
    static constexpr float kFar = 2500.0f;

    if (&Block != &m_Text.m_Scene)
    {
        CameraManager::GetInstance().SetClipPlanes(Block.m_NearClip, kFar);
    }

    if (snow::ActorWhiteBook* const pBook = snow::PlayableManager::GetInstance().GetBook())
    {
        pBook->SetInScene(false);
    }

    m_Actors.BeginBlock(Block);
    Run(Block, 0.0f, -1.0f, true);
}

bool CEventMan::IsCommandBuilt(uint32_t Type) noexcept
{
    static constexpr uint32_t kBuilt[] = { EventCutBase::kType,  EventCutCamera::kType,   EventCutModel::kType,  EventCutEnd::kType,
                                           EventCutLight::kType, EventCutEffect::kType,   EventCutFade::kType,   EventAreaParam::kType,
                                           EventCutScreen::kType, EventCutMaterial::kType, EventCutMapParts::kType,
                                           EventCutMapLights::kType, EventCutBook::kType,    EventCutDrawShader::kType,
                                           EventObjectMessage::kType, EventCutPadShake::kType };

    return std::ranges::find(kBuilt, Type) != std::end(kBuilt) || IsEventBlur(Type);
}

/** @brief One command of the lists beside the text; what they do is the same as that of the lines. A part of 0x140389F40 (read). */
void CEventMan::ReadCommand(const tp::fwk::ActionCommand& Command, int32_t Cut)
{
    EventBlock& Block = Cut == 0 ? m_Text.m_Scene : m_Text.m_Cuts[static_cast<size_t>(Cut) - 1];

    switch (Command.m_Type)
    {
    case EventCutBase::kType:
    case EventCutCamera::kType:
        break; // read before all else

    case EventCutModel::kType:
        AddEventModel(Command.As<EventCutModel>(), Block);
        break;

    case EventCutEnd::kType:
        Block.m_bIsLast = true;
        break;

    case EventCutFade::kType:
    {
        const auto& Source = Command.As<EventCutFade>();
        Block.m_Fades.push_back({ Source.m_Colour, Source.m_bHidesPicture == 0, static_cast<float>(Source.m_StartFrame) * kSecondsPerFrame,
                                  static_cast<float>(Source.m_EndFrame) * kSecondsPerFrame });
        break;
    }

    case EventCutMapParts::kType:
    {
        const auto& Source = Command.As<EventCutMapParts>();
        Block.m_Switches.push_back({ EventSwitch::Kind::MapParts, Source.m_Number, 0, Source.m_bIsVisible != 0,
                                     static_cast<float>(Source.m_StartFrame) });
        break;
    }

    case EventCutMapLights::kType:
    {
        const auto& Source = Command.As<EventCutMapLights>();

        if (Source.m_Group != EventCutMapLights::kDefaultGroup)
        {
            Block.m_Switches.push_back({ EventSwitch::Kind::LampGroup, Source.m_Group, 0, Source.m_bIsOn != 0,
                                         static_cast<float>(Source.m_StartFrame_maybe) });
        }

        break;
    }

    case EventCutBook::kType:
        Block.m_Books.push_back({ { GetEventModelName(Command.As<EventCutBook>().m_Model), 0 } });
        break;

    case EventCutPadShake::kType:
    {
        const auto& Source = Command.As<EventCutPadShake>();
        const char* const pName = Source.m_Name.Get();
        Block.m_PadShakes.push_back({ pName != nullptr ? pName : "", static_cast<float>(Source.m_StartFrame) });
        break;
    }

    case EventObjectMessage::kType:
    {
        const auto& Source = Command.As<EventObjectMessage>();
        Block.m_Messages.push_back({ { GetEventModelName(Source.m_Model), Source.m_Number }, static_cast<float>(Source.m_StartFrame),
                                     Source.m_Message, Source.m_Value });
        break;
    }

    case EventCutLight::kType:
        m_Lights.Add(Command.As<EventCutLight>(), Cut, m_Curves);
        break;

    case EventCutEffect::kType:
        m_Effects.Add(Command.As<EventCutEffect>(), Cut);
        break;

    case EventCutMaterial::kType:
        m_Actors.Add(Command.As<EventCutMaterial>(), Cut, m_Curves);
        break;

    case EventCutDrawShader::kType:
    {
        const auto& Source = Command.As<EventCutDrawShader>();
        Block.m_Shaders.push_back({ { GetEventModelName(Source.m_Model), Source.m_ModelNumber },
                                    static_cast<float>(Source.m_StartFrame),
                                    static_cast<float>(Source.m_ChangeFrames),
                                    Source.m_ShaderSeconds,
                                    Source.m_bIsVisible != 0 });
        break;
    }

    case EventCutScreen::kType:
    {
        const auto& Source = Command.As<EventCutScreen>();
        Block.m_Cards.push_back({ Source.m_Name.Get() != nullptr ? Source.m_Name.Get() : "",
                                  static_cast<float>(Source.m_StartFrame) * kSecondsPerFrame,
                                  static_cast<float>(Source.m_EndFrame) * kSecondsPerFrame });
        break;
    }

    case EventAreaParam::kType:
    {
        const auto& Source = Command.As<EventAreaParam>();
        const uint32_t Number = GetEventAreaNumber(Source.m_Number);
        Block.m_Areas.push_back({ static_cast<float>(Source.m_StartFrame) * kSecondsPerFrame,
                                  static_cast<float>(Source.m_ChangeFrames) * kSecondsPerFrame, Number, Number });
        break;
    }

    default:
        if (!ReadEventBlur(Command, Block) && m_UnbuiltCommands.insert(Command.m_Type).second)
        {
            capgras::Log("%s: commands with the number %u are not built", m_Name.c_str(), Command.m_Type);
        }

        break;
    }
}

/** @brief The lists are called "cut_01" and so on, and "cut_00" for the whole scene. */
void CEventMan::ReadLists(void)
{
    m_Effects.Add(m_Text.m_Scene, 0);

    for (size_t Cut = 0; Cut < m_Text.m_Cuts.size(); ++Cut)
    {
        m_Effects.Add(m_Text.m_Cuts[Cut], static_cast<int32_t>(Cut) + 1);
    }

    for (const std::unique_ptr<tp::res::Resource>& File : m_TextPack->GetResources())
    {
        const auto* const pLists = dynamic_cast<const tp::fwk::ResActionCommand*>(File.get());

        for (int32_t Cut = 0; pLists != nullptr && Cut <= static_cast<int32_t>(m_Text.m_Cuts.size()); ++Cut)
        {
            char Name[16];
            snprintf(Name, std::size(Name), "cut_%02d", Cut);

            const tp::fwk::ActionCommandList* const pList = pLists->Find(tp::fnd::HashText(Name));

            for (uint32_t Index = 0; pList != nullptr && Index < pList->m_Count; ++Index)
            {
                ReadCommand(*pList->m_Commands.Get()[Index].Get(), Cut);
            }
        }
    }
}

/** @brief Those that a cut has switched are as before. 0x1403F6F90 (read): retail keeps two words, one of them for the scenes. */
void CEventMan::RestoreLampGroups(void) const
{
    for (uint8_t Group = 0; Group < CLightMan::kGroupCount; ++Group)
    {
        CLightMan::GetInstance().SetGroupOn(Group, (m_LampGroupsBefore & (1u << Group)) != 0);
    }
}

/** @brief 0x14039D030 (read), as far as it is built. */
void CEventMan::EndBlock(const EventBlock& Block)
{
    RestoreLampGroups();
    m_Actors.EndBlock(Block);
    m_Effects.EndCut(GetNumber(Block));

    for (const EventCard& Card : Block.m_Cards)
    {
        EventCards::GetInstance().Hide(Card.m_Name);
    }
}

/** @brief In 0x14039BB10 (read). */
static void TellEverybody(int32_t Message)
{
    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        Actor->HandleMessage({ Message });
    }
}

/** @brief Ours, for GoToCut: how the parts of the map are that the scene switches. */
void CEventMan::KeepMapParts(void)
{
    m_MapPartsBefore.clear();

    const auto KeepBlock = [this](const EventBlock& Block)
    {
        for (const EventSwitch& Switch : Block.m_Switches)
        {
            if (Switch.m_Kind == EventSwitch::Kind::MapParts)
            {
                const auto Group = static_cast<uint32_t>(Switch.m_Number);
                m_MapPartsBefore.try_emplace(Group, BgManager::GetInstance().FindPartGroup(Group));
            }
        }
    };

    KeepBlock(m_Text.m_Scene);
    std::ranges::for_each(m_Text.m_Cuts, KeepBlock);
}

bool CEventMan::Start(const StartValues& Values)
{
    if (!IsLoaded())
    {
        return false;
    }

    m_Values = Values;
    m_Cut = 0;
    m_SceneTime = m_TimeInCut = m_WholeTimeInCut = 0.0;
    m_bIsRunning = true;
    m_bIsSkipped = false;
    m_FramesToRelease = 0;
    m_Clock = {};
    m_SoundName = MakeLower(m_SoundName.empty() ? "ma_" + m_Name : m_SoundName);
    m_AreaBefore = StageEnvironmentManager::GetInstance().GetNumber();
    m_WindBefore = snow::WindAreaSettingMan::GetInstance().GetNumber();
    m_LampGroupsBefore = CLightMan::GetInstance().GetGroupsOn();
    KeepMapParts();

    CameraManager& Cameras = CameraManager::GetInstance();
    CPathCamera& Camera = CPathCamera::GetInstance();

    // 0x14039CA2C (read). Not for the camera of the marks either, which ours does not have (0x1432C48A0).
    if (Cameras.GetActive() != nullptr && !Cameras.IsActive(Camera))
    {
        m_pCameraBefore = Cameras.GetActive();
    }

    Cameras.Remove(Camera);
    Cameras.Add(Camera);
    Cameras.SetActive(Camera, Values.m_CameraBlendIn, CameraBlend::FromPicture);

    m_Actors.Create(m_Text);

    snow::PartnerSwitch::GetInstance().Return();

    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->EnterScene();
        pPlayer->SetShown(false);
        snow::PlayableManager::GetInstance().SetWeaponShownByScene(true);
    }

    TellEverybody(ActorMessage::kSceneBegins);
    SetCamera(m_Text.m_Cuts[0]);
    Camera.MoveTo(static_cast<float>(m_Text.m_Cuts[0].m_Camera.m_Start));
    BeginBlock(m_Text.m_Scene);
    BeginBlock(m_Text.m_Cuts[0]);
    ScriptCaptions::GetInstance().GetBoard().Open(false);
    ScriptCaptions::GetInstance().StartScene(m_Name);
    SkipMan::GetInstance().Reset();
    capgras::Log("%s begins", m_Name.c_str());

    return true;
}

void CEventMan::JumpTo(int32_t Cut)
{
    if (Cut < 0 || Cut >= static_cast<int32_t>(m_Text.m_Cuts.size()))
    {
        return;
    }

    const EventBlock& Next = m_Text.m_Cuts[Cut];
    EndBlock(m_Text.m_Cuts[m_Cut]);
    m_Cut = Cut;
    m_TimeInCut = m_WholeTimeInCut = 0.0;
    m_SceneTime = Next.m_Beginning;
    SetCamera(Next);
    BeginBlock(Next);
}

// ---- Back and on ------------------------------------------------------------------------------------------------------------------------

void CEventMan::GoToCut(int32_t Cut)
{
    if (!m_bIsRunning || Cut < 0 || Cut >= static_cast<int32_t>(m_Text.m_Cuts.size()))
    {
        return;
    }

    const EventBlock& Next = m_Text.m_Cuts[Cut];
    const EventPast Past = FindEventPast(m_Text, Cut);
    const auto Beginning = static_cast<float>(Next.m_Beginning);

    ScriptSounds::GetInstance().StopSe(ScriptSounds::kSceneSlot, 0.0f);
    m_Clock = {};
    m_Clock.m_bIsByFrames = true;

    // Out of the one that runs, and then as if all before the next had been, and nothing behind it.
    EndBlock(m_Text.m_Cuts[m_Cut]);
    EndBlock(m_Text.m_Scene);
    m_Actors.CatchUp(m_Text, Cut, Past);

    for (const auto& [Group, Before] : m_MapPartsBefore)
    {
        BgManager::GetInstance().RestorePartGroup(Group, Before);
    }

    for (const EventSwitch& Switch : Past.m_MapParts)
    {
        BgManager::GetInstance().SetPartGroupShown(static_cast<uint32_t>(Switch.m_Number), Switch.m_bIsOn);
    }

    m_Cut = Cut;
    m_TimeInCut = m_WholeTimeInCut = 0.0;
    m_SceneTime = Next.m_Beginning;
    BeginBlock(m_Text.m_Scene);
    Run(m_Text.m_Scene, Beginning, 0.0f, false);
    ApplyPicture(Past);

    SetCamera(Next);
    CPathCamera::GetInstance().MoveTo(static_cast<float>(Next.m_Camera.m_Start));
    BeginBlock(Next);

    ScriptCaptions::GetInstance().StartScene(m_Name);
    ScriptCaptions::GetInstance().SkipSceneTo(Beginning);
}

/** @brief The light and the colour over the picture that a cut finds. */
void CEventMan::ApplyPicture(const EventPast& Past) const
{
    if (Past.m_Area)
    {
        StageEnvironmentManager::GetInstance().ChangeTo(Past.m_Area->m_Number, 0.0f);
        snow::WindAreaSettingMan::GetInstance().ChangeTo(Past.m_Area->m_WindNumber, 0.0f);
    }

    ScreenFade& Picture = ScreenFade::GetSceneInstance();
    Picture.ShowPicture(ScreenFade::Colour::Black, 0.0f);

    if (Past.m_Fade)
    {
        const auto Colour = static_cast<ScreenFade::Colour>(Past.m_Fade->m_Colour);
        const float Seconds = Past.m_FadeSecondsLeft;
        Past.m_Fade->m_bShowsPicture ? Picture.ShowPicture(Colour, Seconds) : Picture.HidePicture(Colour, Seconds);
    }
}

void CEventMan::RestartSound(void)
{
    if (!m_bIsRunning)
    {
        return;
    }

    m_Clock = {};
    m_Clock.m_bWasRestarted = true;
    m_Clock.m_Position = m_SceneTime;
    m_Clock.m_Sound = ScriptSounds::GetInstance().PlayScene(m_SoundName.c_str(), ScriptSounds::kSceneSlot, 1.0f, 0.0f);
    CAudioMan::GetInstance().Seek(m_Clock.m_Sound, static_cast<float>(m_SceneTime));
}

void CEventMan::SetSoundPaused(bool IsPaused) const
{
    CAudioMan& Audio = CAudioMan::GetInstance();
    const bool IsKnown = Audio.IsPlaying(m_Clock.m_Sound) || m_Clock.m_bWasRestarted;

    Audio.SetPaused(IsKnown ? m_Clock.m_Sound : Audio.FindScene(m_SoundName.c_str()), IsPaused);
}

// ---- The clock --------------------------------------------------------------------------------------------------------------------------

double CEventMan::GetStep(double DeltaSeconds)
{
    CAudioMan& Audio = CAudioMan::GetInstance();

    if (m_Clock.m_bIsByFrames)
    {
        return DeltaSeconds;
    }

    if (!Audio.IsPlaying(m_Clock.m_Sound) && !m_Clock.m_bWasRestarted)
    {
        m_Clock.m_Sound = Audio.FindScene(m_SoundName.c_str());
    }

    const bool IsPlaying = Audio.IsPlaying(m_Clock.m_Sound);

    if (!m_Clock.m_bWasAsked || IsPlaying != m_Clock.m_bWasPlaying)
    {
        capgras::Log("%s, %.2f s: its clock is %s", m_Name.c_str(), m_SceneTime, IsPlaying ? "the sound" : "the time of the frames");
        m_Clock.m_bWasAsked = true;
        m_Clock.m_bWasPlaying = IsPlaying;
    }

    if (!IsPlaying)
    {
        return DeltaSeconds;
    }

    const double Step = std::max(Audio.GetPosition(m_Clock.m_Sound) - m_Clock.m_Position, 0.0);
    m_Clock.m_Position += Step;

    return Step;
}

std::optional<float> CEventMan::GetCurveValue(const EventCurveLine& Line, float Frame) const
{
    const auto Pack = m_CurvePacks.find(Line.m_File);

    if (!Line.IsAt(Frame) || Pack == m_CurvePacks.end() || !Pack->second || !Pack->second->IsReady())
    {
        return std::nullopt;
    }

    for (const std::unique_ptr<tp::res::Resource>& Part : Pack->second->GetResources())
    {
        if (const auto* const pFile = dynamic_cast<const tp::res::ResFile*>(Part.get()))
        {
            return EventCurveFile::GetValue(pFile->GetHeader(), Frame - Line.m_FirstFrame);
        }
    }

    return std::nullopt;
}

std::optional<float> CEventMan::FindCurveValue(const EventBlock& Block, EventCurveLine::Kind What, float Frame) const
{
    for (const EventCurveLine& Line : Block.m_CurveLines)
    {
        if (const auto Value = Line.m_Kind == What ? GetCurveValue(Line, Frame) : std::nullopt)
        {
            return Value;
        }
    }

    return std::nullopt;
}

bool CEventMan::UpdateSkip(void)
{
    static constexpr float kMostSeconds = 1.0f;  // +0x27190C
    static constexpr float kNearlyThere = 0.8f;  // 0x140D4F088
    static constexpr auto kColour = ScreenFade::Colour::Black; // +0x271908

    ScreenFade& Fade = ScreenFade::GetSceneInstance();

    if (!m_bIsSkipped)
    {
        if (!SkipMan::GetInstance().IsWanted())
        {
            return false;
        }

        // As long as the cut goes on if that is nearly as long, and never beyond the end of the scene.
        const EventCamera& Camera = m_Text.m_Cuts[m_Cut].m_Camera;
        const float ToEnd = m_Text.m_Length - static_cast<float>(m_SceneTime);
        const auto ToCutEnd = static_cast<float>(Camera.m_Length - m_TimeInCut);
        const float Share = ToCutEnd / kMostSeconds;
        const float Wanted = Share < 1.0f && Share > kNearlyThere ? ToCutEnd : kMostSeconds;
        float Seconds = kMostSeconds > ToEnd ? ToEnd - kSecondsPerFrame : kMostSeconds;

        if (Seconds > Wanted)
        {
            Seconds = Wanted - kSecondsPerFrame;
        }

        m_bIsSkipped = true;
        SkipMan::GetInstance().Reset();
        Fade.HidePicture(kColour, Seconds);
        ScriptSounds::GetInstance().StopSe(ScriptSounds::kSceneSlot, Seconds);

        return false;
    }

    if (!Fade.IsDone())
    {
        return false;
    }

    Finish(true);

    return true;
}

void CEventMan::NextCut(double TimeInCut)
{
    EndBlock(m_Text.m_Cuts[m_Cut]);
    ++m_Cut;
    m_TimeInCut = m_WholeTimeInCut = TimeInCut;

    const EventBlock& Next = m_Text.m_Cuts[m_Cut];
    SetCamera(Next);
    CPathCamera::GetInstance().MoveTo(static_cast<float>(Next.m_Camera.m_Start));
    BeginBlock(Next);
}

float CEventMan::Execute(float DeltaSeconds)
{
    static constexpr double kAlmostOne = 0.9999989867210388; // 0x140B86198
    static constexpr double kOne = 1.0;

    UpdateLoading();

    if (m_FramesToRelease > 0)
    {
        if (--m_FramesToRelease == 0)
        {
            ReleaseNow();
        }

        return DeltaSeconds;
    }

    if (!m_bIsRunning)
    {
        return DeltaSeconds;
    }

    double Step = GetStep(DeltaSeconds);
    const auto Frame = static_cast<float>((m_TimeInCut + Step) * kFramesPerSecond);
    Step *= FindCurveValue(m_Text.m_Cuts[m_Cut], EventCurveLine::Kind::Time, Frame).value_or(1.0f);

    if (UpdateSkip())
    {
        return DeltaSeconds;
    }

    const double SceneBefore = m_SceneTime;
    double Before = m_TimeInCut;
    const EventBlock* pCut = &m_Text.m_Cuts[m_Cut];

    m_WholeTimeInCut += Step;
    m_TimeInCut = std::min(m_TimeInCut + Step, pCut->m_Camera.m_Length);
    m_SceneTime = pCut->m_Beginning + m_TimeInCut;

    if (CPathCamera::GetInstance().HasEnded())
    {
        if (m_Cut + 1 >= static_cast<int32_t>(m_Text.m_Cuts.size()) || pCut->m_bIsLast)
        {
            Finish(false);

            return DeltaSeconds;
        }

        const auto Path = m_Cameras.find(pCut->m_Camera.m_File);
        const double PathLength = Path != m_Cameras.end() ? Path->second.GetLength() - pCut->m_Camera.m_Start : 0.0;

        NextCut(static_cast<float>(std::max(m_WholeTimeInCut - std::min(PathLength, pCut->m_Camera.m_Length), 0.0)));
        pCut = &m_Text.m_Cuts[m_Cut];
        Before = 0.0;
    }

    const float Passed = static_cast<float>(std::max(m_TimeInCut - Before, 0.0));

    // The last frame of a cut is not left any more, so that nothing behind it is seen for a moment.
    const auto LastFrame = static_cast<int32_t>((pCut->m_Camera.m_Length + kAlmostOne - kOne) * kFramesPerSecond);
    const float Last = static_cast<float>(LastFrame) * kSecondsPerFrame;

    Run(m_Text.m_Scene, static_cast<float>(m_SceneTime), static_cast<float>(SceneBefore), false);
    Run(*pCut, std::min(static_cast<float>(m_TimeInCut), Last), std::min(static_cast<float>(Before), Last), false);
    CPathCamera::GetInstance().MoveTo(static_cast<float>(pCut->m_Camera.m_Start + m_TimeInCut));

    ScriptCaptions::GetInstance().UpdateScene(Passed);
    m_Lights.Shine(m_Cut + 1, static_cast<float>(m_SceneTime), static_cast<float>(m_TimeInCut));

    const auto FindActor = [this](const EventEffect& Line, int32_t Cut)
    {
        const EventBlock& Block = Cut == 0 ? m_Text.m_Scene : m_Text.m_Cuts[static_cast<size_t>(Cut) - 1];

        return m_Actors.Find(Block, Line.m_Model, Line.m_ModelNumber);
    };

    m_Effects.Update(m_Cut + 1, static_cast<float>(m_SceneTime), static_cast<float>(m_TimeInCut), FindActor);

    return Passed;
}

/** @brief What stands with the lines DRAW in retail but is about no actor. In 0x140397930 (read). */
void CEventMan::RunSwitches(const EventBlock& Block, float Now, float Before, bool IsFirst)
{
    for (const EventSwitch& Switch : Block.m_Switches)
    {
        if (!IsEventDue(Switch.m_Frame * kSecondsPerFrame, Now, Before, IsFirst))
        {
            continue;
        }

        switch (Switch.m_Kind)
        {
        case EventSwitch::Kind::Effect:
            m_Effects.SetShown(GetNumber(Block), Switch);
            break;
        case EventSwitch::Kind::LampGroup:
            CLightMan::GetInstance().SetGroupOn(static_cast<uint8_t>(Switch.m_Number), Switch.m_bIsOn);
            break;
        case EventSwitch::Kind::MapParts:
            BgManager::GetInstance().SetPartGroupShown(static_cast<uint32_t>(Switch.m_Number), Switch.m_bIsOn);
            break;
        }
    }

    for (const EventPadShake& Shake : Block.m_PadShakes)
    {
        if (IsEventDue(Shake.m_Frame * kSecondsPerFrame, Now, Before, IsFirst))
        {
            snow::PadShakes::GetInstance().Play(Shake.m_Name.c_str());
        }
    }

    for (const EventMessage& Line : Block.m_Messages)
    {
        if (!IsEventDue(Line.m_Frame * kSecondsPerFrame, Now, Before, IsFirst))
        {
            continue;
        }

        if (CActor* const pActor = m_Actors.Find(Block, Line.m_Model, Line.m_Number))
        {
            pActor->HandleMessage({ Line.m_Message, nullptr, Line.m_Value, Line.m_Count });
        }
    }

    snow::ActorWhiteBook* const pBook = snow::PlayableManager::GetInstance().GetBook();

    for (const EventBook& Line : Block.m_Books)
    {
        if (pBook == nullptr || !IsEventDue(Line.m_Start, Now, Before, IsFirst))
        {
            continue;
        }

        if (Line.m_OnlyPresence)
        {
            pBook->SetInScene(*Line.m_OnlyPresence);
            continue;
        }

        using Side = snow::ActorWhiteBook::Side;
        const Side Where = Line.m_Place == EventBook::Place::Above   ? Side::Above
                           : Line.m_Place == EventBook::Place::Right ? Side::Right
                                                                     : Side::Left;
        pBook->ShowInScene(m_Actors.Find(Block, Line.m_Model, Line.m_Number), Where, Line.m_bWithEffect);
    }
}

void CEventMan::Run(const EventBlock& Block, float Now, float Before, bool IsFirst)
{
    for (const EventAreaChange& Change : Block.m_Areas)
    {
        if (IsEventDue(Change.m_Start, Now, Before, IsFirst))
        {
            StageEnvironmentManager::GetInstance().ChangeTo(Change.m_Number, Change.m_Seconds);
            snow::WindAreaSettingMan::GetInstance().ChangeTo(Change.m_WindNumber, Change.m_Seconds);
        }
    }

    m_Actors.Run(Block, { .m_Cut = GetNumber(Block),
                          .m_Now = Now,
                          .m_Before = Before,
                          .m_bIsFirst = IsFirst,
                          .m_TimeInCut = static_cast<float>(m_TimeInCut),
                          .m_ShaderTime = m_ShaderTime });

    for (const EventCard& Card : Block.m_Cards)
    {
        if (IsEventDue(Card.m_Start, Now, Before, IsFirst))
        {
            EventCards::GetInstance().Show(Card.m_Name);
        }

        if (IsEventDue(Card.m_End, Now, Before, IsFirst))
        {
            EventCards::GetInstance().Hide(Card.m_Name);
        }
    }

    RunSwitches(Block, Now, Before, IsFirst);

    // The one of a skipped scene must not be disturbed.
    if (m_bIsSkipped)
    {
        return;
    }

    for (const EventFade& Fade : Block.m_Fades)
    {
        if (IsEventDue(Fade.m_Start, Now, Before, IsFirst))
        {
            ScreenFade& Picture = ScreenFade::GetSceneInstance();
            const auto Colour = static_cast<ScreenFade::Colour>(Fade.m_Colour);
            const float Seconds = Fade.m_End - Fade.m_Start;
            Fade.m_bShowsPicture ? Picture.ShowPicture(Colour, Seconds) : Picture.HidePicture(Colour, Seconds);
        }
    }

    RunEventBlurs(Block, Now, Before, IsFirst, m_Curves);

    if (const auto Strength = FindCurveValue(Block, EventCurveLine::Kind::CameraBlur, Now * static_cast<float>(kFramesPerSecond)))
    {
        snow::ScreenEffects::GetInstance().SetCameraBlurStrength(*Strength);
    }

    // In 0x14039B1E0 (read), as the strength of the blur.
    for (const EventCurveLine& Line : Block.m_CurveLines)
    {
        CActorModelBase* const pActor =
            Line.m_Kind == EventCurveLine::Kind::ColorAlpha ? m_Actors.Find(Block, Line.m_Actor.m_Model, Line.m_Actor.m_Number) : nullptr;

        if (const auto Alpha = pActor != nullptr ? GetCurveValue(Line, Now * static_cast<float>(kFramesPerSecond)) : std::nullopt)
        {
            pActor->SetColorAlpha(*Alpha);
        }
    }
}

// ---- The end ----------------------------------------------------------------------------------------------------------------------------

void CEventMan::Finish(bool IsSkipped)
{
    if (!m_bIsRunning)
    {
        return;
    }

    m_bIsRunning = false;
    snow::ScreenEffects::GetInstance().Reset(); // 0x14039CC0E and 0x14039D6E6
    EndBlock(m_Text.m_Scene);
    EndBlock(m_Text.m_Cuts[m_Cut]);
    CPathCamera::GetInstance().Stop();

    m_Actors.Finish(m_Text, IsSkipped);
    TellEverybody(ActorMessage::kSceneIsOver);

    // Retail can be told to leave the board once (+0x271960, read); by whom was not seen.
    ScriptCaptions& Captions = ScriptCaptions::GetInstance();
    CLightMan::GetInstance().SetSceneLights({}, {});
    Captions.CloseAll();
    Captions.GetBoard().Close(false);
    Captions.GetBoard().HideSkipNote();
    Captions.ClosePicture();

    capgras::Log("%s is over after %.2f s, in cut %d%s", m_Name.c_str(), m_SceneTime, m_Cut + 1, IsSkipped ? "; it was skipped" : "");
}

void CEventMan::Release(int32_t Frames)
{
    Finish(false);
    m_FramesToRelease = Frames;

    if (Frames <= 0)
    {
        ReleaseNow();
    }
}

void CEventMan::ReleaseNow(void)
{
    static constexpr float kSecondsBack = 1.0f;
    static constexpr float kDelay = 0.3f;

    CameraManager& Cameras = CameraManager::GetInstance();

    if (IsLoaded() && Cameras.IsActive(CPathCamera::GetInstance()))
    {
        Cameras.ResetClipPlanes();

        // A room that is seen from the side stays one. 0x1403974F2 (read): the free camera only if there was none.
        CCamera& Back = Cameras.Has(m_pCameraBefore) ? *m_pCameraBefore : CSnowCamera::GetInstance();
        Cameras.SetActive(Back, m_Values.m_CameraBlendOut, CameraBlend::FromPicture);

        if (snow::PlayableManager::GetInstance().GetPlayer() != nullptr)
        {
            CSnowCamera::GetInstance().LookFromBehind();
        }

        if (m_Values.m_bRestoresArea)
        {
            // At once behind a fade, where nobody sees it.
            const float Seconds = ScreenFade::GetSceneInstance().GetCover() > 0.0f || ScreenFade::GetInstance().GetCover() > 0.0f
                                      ? 0.0f
                                      : kSecondsBack;
            StageEnvironmentManager::GetInstance().ChangeTo(m_AreaBefore, Seconds);
            snow::WindAreaSettingMan::GetInstance().ChangeTo(m_WindBefore, Seconds);
        }

        if (m_Values.m_bShowsPicture)
        {
            for (ScreenFade* const pFade : { &ScreenFade::GetSceneInstance(), &ScreenFade::GetInstance() })
            {
                if (pFade->GetCover() > 0.0f)
                {
                    pFade->ShowPictureLater(kSecondsBack, kDelay);
                }
            }
        }
    }

    m_bIsRunning = false;
    m_pCameraBefore = nullptr;
    m_FramesToRelease = 0;
    m_LoadStep = LoadStep::Nothing;
    m_Actors.Remove(m_bIsSkipped);
    EventCards::GetInstance().Release();
    m_Lights.Clear();
    m_Effects.Clear();
    m_Text = {};
    m_Cameras.clear();
    m_CameraPacks.clear();
    m_CurvePacks.clear();
    m_Curves.Set(nullptr);
    m_TextPack.Reset();
    AssetManager::GetInstance().Release(AssetManager::Owner::EventScene);
}
