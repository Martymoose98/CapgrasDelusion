#include "game/EventActors.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <memory>
#include <span>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/AssetManager.h"
#include "game/CScriptMan.h"
#include "game/CompanionMan.h"
#include "game/CurveManager.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/TaskSound.h"
#include "game/WeaponMan.h"
#include "libtp/fwk/ResourceManager.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::fnd::SharedHandle;
using tp::mot::MotionPackages;
using tp::res::ResourcePack;

static constexpr float kFramesPerSecond = 60.0f;

static std::string MakeLower(std::string Text)
{
    std::transform(Text.begin(), Text.end(), Text.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Text;
}

enum EventChannel : int32_t
{
    Channel_Body = 0,
    Channel_Added = 1, // ADD_MOTION: the face
};

// ---- Who is who -------------------------------------------------------------------------------------------------------------------------

static bool IsOneOf(std::span<const char* const> Names, const std::string& Name) noexcept
{
    return std::ranges::any_of(Names, [&Name](const char* pOther) { return Name == pOther; });
}

static bool HasPart(const std::string& Name, const char* pPart) noexcept { return Name.find(pPart) != std::string::npos; }

/** @brief Whoever is played, as they stand in the map. 0x140395090 (read), with the names at 0x140B85700. */
static bool IsPlayerThemselves(const std::string& Model) noexcept
{
    static constexpr const char* kNames[] = { "nier013", "nier014", "nier025", "kaine015" };

    return IsOneOf(kNames, Model);
}

/** @brief Somebody whom the scene brings in their place. 0x140394E90 (read). */
static bool IsPlayersPart(const std::string& Model) noexcept
{
    static constexpr const char* kNames[] = { "nier010", "nier011", "nier020", "nier030" };

    return IsOneOf(kNames, Model) || IsPlayerThemselves(Model);
}

/** @brief The two who can go with the player. 0x140394D30 and 0x140394F80 (read). */
static bool IsKaine(const std::string& Model) noexcept { return Model == "kaine010"; }
static bool IsEmil(const std::string& Model) noexcept { return Model == "snow020" || Model == "snow030"; }

/**
 * @brief At the end of a scene the player's part does what the player will do in the game: there the motions have other names, for some of
 * them one for each kind of weapon. In 0x140378370 (read).
 */
static std::string GetMotionOfGame(const std::string& Name, uint8_t WeaponKind)
{
    struct Row
    {
        const char* m_pInScene;
        const char* m_pBefore; // the weapon
        const char* m_pAfter;
        bool m_bHasWeapon;
    };

    static constexpr Row kRows[] = {
        { "_01_stay^lo_01", "", "_idle_lp", false },
        { "_01_holdstay^s_01", "", "_idle_st", true },
        { "_01_holdstay^lo_01", "", "_idle_lp", true },
        { "_changeidle", "", "_changeIdle", true },
        { "eid_9320_a0310_c14_", "eid_9320_a0310_c14", "", true },
    };
    static constexpr const char* kStays = "_stay_changeidle";
    static constexpr const char* kWeapons[] = { "_sws", "_swl", "_spr" };

    const auto Found = std::ranges::find_if(kRows, [&Name](const Row& Next) { return HasPart(Name, Next.m_pInScene); });

    if (Found == std::end(kRows) || HasPart(Name, kStays) || (Found->m_bHasWeapon && WeaponKind >= std::size(kWeapons)))
    {
        return {};
    }

    return std::string(Found->m_pBefore) + (Found->m_bHasWeapon ? kWeapons[WeaponKind] : "") + Found->m_pAfter;
}

// ---- Files ------------------------------------------------------------------------------------------------------------------------------

static bool IsPackThere(const std::string& Name)
{
    tp::res::AssetArchiveContainer& Archives = tp::fwk::ResourceManager::GetInstance().GetLoader().GetArchives();

    return Archives.Find(tp::fnd::HashTextPtr(Name.c_str())).m_pFile != nullptr;
}

static SharedHandle<ResourcePack> LoadIfThere(const std::string& Name)
{
    AssetManager& Assets = AssetManager::GetInstance();

    return IsPackThere(Name) ? Assets.Load(AssetManager::Owner::EventScene, Name.c_str()) : SharedHandle<ResourcePack>();
}

/** @brief Where a model can be, in the order in which ours looks. */
static std::array<std::string, 4> GetModelPlaces(const std::string& Folder, const std::string& Name)
{
    return { Folder + "eventmodel/" + Name, "snow/chara/" + Name, "snow/obj/" + Name, "snow/weapon/" + Name };
}

bool EventActors::IsModelThere(const std::string& Folder, const std::string& Name)
{
    return std::ranges::any_of(GetModelPlaces(Folder, Name), &IsPackThere);
}

/** @brief The first of several that is there. */
static SharedHandle<ResourcePack> LoadFirst(std::span<const std::string> Names)
{
    for (const std::string& Name : Names)
    {
        if (SharedHandle<ResourcePack> Pack = LoadIfThere(Name))
        {
            return Pack;
        }
    }

    return {};
}

/** @brief The clothes that the player has chosen: 0x140392B60 and 0x140392C10 (read) have another model and other motions for each. */
static void CheckClothes(const std::string& Model)
{
    static constexpr const char* kWithClothes[] = { "nier010", "nier020", "kaine010", "kaine015" }; // the rows of 0x140B84CD0
    const auto& Chosen = CScriptMan::GetInstance().GetSettings().m_Clothes;

    if (std::ranges::find(kWithClothes, Model) != std::end(kWithClothes) &&
        std::ranges::any_of(Chosen, [](uint32_t Number) { return Number != 0; }))
    {
        capgras::NotBuilt(0x140392B60, "actors of a scene in the clothes that the player has chosen");
    }
}

/** @brief A list in the program (0x141101BC0) says where a model is; ours looks: a scene's own comes first (0x1403F85F0, read). */
EventActors::ModelFiles EventActors::LoadModel(const std::string& Folder, const std::string& Name) const
{
    const std::string Own = Folder + "eventmodel/" + Name;
    ModelFiles Files;

    CheckClothes(Name);
    Files.m_Model = LoadFirst(GetModelPlaces(Folder, Name));
    Files.m_Motions = LoadIfThere(Own + "_cmpl");

    // Faces go by the voices; not every scene has them in English.
    const bool IsEnglish = TaskSound::GetInstance().HasEnglishVoices();
    const std::array<std::string, 2> Faces = { Own + "_f_en_cmpl", Own + "_f_jp_cmpl" };
    Files.m_FaceMotions = IsEnglish ? LoadFirst(Faces) : LoadIfThere(Faces.back());

    if (!Files.m_Model)
    {
        capgras::Log("a scene has no model %s", Name.c_str());
    }

    return Files;
}

void EventActors::Load(const std::string& Folder, const EventSceneText& Text)
{
    const auto LoadBlock = [this, &Folder](const EventBlock& Block)
    {
        for (const EventModel& Line : Block.m_Models)
        {
            m_Paths.Load(Folder, Line.m_PathFile);

            if (!m_Files.contains(Line.m_Name))
            {
                m_Files.emplace(Line.m_Name, LoadModel(Folder, Line.m_Name));
            }
        }
    };

    LoadBlock(Text.m_Scene);
    std::ranges::for_each(Text.m_Cuts, LoadBlock);
}

// ---- Coming and going -------------------------------------------------------------------------------------------------------------------

/** @brief By the whole name; else by what stands behind the first "_". In 0x140378370 (read). */
static int32_t FindMotion(const CActorModelBase& Actor, const std::string& Name)
{
    const int32_t Motion = Actor.GetMotion().Find(Name);
    const size_t Mark = Name.find('_');

    return Motion == MotionPackages::kNoMotion && Mark != std::string::npos ? Actor.GetMotion().Find(Name.substr(Mark)) : Motion;
}

/** @brief What a line makes somebody play in the end. In 0x140378370 (read). */
EventActors::MotionStart EventActors::GetMotionStart(const Role& Part, const EventMotion& Line)
{
    static constexpr const char* kIdle = "_idle_lp";
    static constexpr const char* kIdleWithWeapon = "_sws_idle_lp";

    const CActorModelBase* const pActor = GetActor(Part);
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const Guest* const pGuest = FindGuest(Part.m_Actor);
    MotionStart Start = { MotionPackages::kNoMotion, Line.m_Frame, Line.m_Root };

    if (pActor == nullptr)
    {
        return Start;
    }

    // The player is seen as they stand about in the map, and that goes on. Retail asks for the names of three scenes; no other has the
    // player themselves in it (measured).
    if (pPlayer != nullptr && pGuest != nullptr && IsPlayerThemselves(Line.m_Model) && HasPart(Line.m_Motion, kIdle))
    {
        return { FindMotion(*pActor, pPlayer->HasWeaponInHand() ? kIdleWithWeapon : kIdle), pGuest->m_FrameBefore, Line.m_Root };
    }

    if (const std::string Name = Part.m_bGoesOver && pPlayer != nullptr && !Line.m_bIsAdded
                                     ? GetMotionOfGame(Line.m_Motion, pPlayer->GetWeaponKind())
                                     : std::string();
        !Name.empty())
    {
        Start.m_Motion = FindMotion(*pActor, Name);
        Start.m_Root = EventMotion::Root::Moves;
    }
    else
    {
        Start.m_Motion = FindMotion(*pActor, Line.m_Motion);
    }

    return Start;
}

CActorModelBase* EventActors::CreateActor(const std::string& Model) const
{
    const auto Files = m_Files.find(Model);

    if (Files == m_Files.end() || !Files->second.m_Model || !Files->second.m_Model->IsReady())
    {
        return nullptr;
    }

    auto* const pActor = dynamic_cast<CActorModelBase*>(ActorMan::GetInstance().Create(ActorMan::ClassNumber::Event, CMatrix()));

    if (pActor == nullptr || !pActor->SetModel(Files->second.m_Model))
    {
        capgras::Log("the model %s of a scene cannot be used", Model.c_str());
        return pActor;
    }

    AddMotions(*pActor, Model);
    pActor->SetMovedByScene(true);
    pActor->SetShown(false);

    return pActor;
}

void EventActors::AddMotions(CActorModelBase& Actor, const std::string& Model) const
{
    const auto Files = m_Files.find(Model);

    if (Files == m_Files.end())
    {
        return;
    }

    for (const SharedHandle<ResourcePack>& Motions : { Files->second.m_Motions, Files->second.m_FaceMotions })
    {
        if (Motions && Motions->IsReady() && !Actor.GetMotion().AddMotions(*Motions))
        {
            capgras::Log("there is no room for the motions %s", Motions->GetName().GetText());
        }
    }
}

/** @brief The one with this number among those that stand there with the model. The beginning of 0x140378370 (read). */
CActorModelBase* EventActors::FindInMap(const EventModel& Line) const
{
    if (IsPlayerThemselves(Line.m_Name))
    {
        return Line.m_Number == 0 ? snow::PlayableManager::GetInstance().GetPlayer() : nullptr;
    }

    // She is there even if she does not go with the player.
    if (IsKaine(Line.m_Name))
    {
        return Line.m_Number == 0 ? CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine) : nullptr;
    }

    if (IsEmil(Line.m_Name))
    {
        capgras::NotBuilt(0x140394F80, "Emil, who goes with the player and acts in a scene: it brings its own");
        return nullptr;
    }

    const auto IsMeant = [this, &Line](const CActorModelBase* pActor)
    {
        const auto IsIt = [pActor](const auto& Own) { return Own.second == pActor->GetHandle(); };

        return pActor != nullptr && !pActor->IsDead() && pActor->GetModelName() == Line.m_Name && std::ranges::none_of(m_Actors, IsIt);
    };

    std::vector<CActorModelBase*> Fitting;

    if (Line.m_Group >= 0)
    {
        for (size_t Index = 0; CActor* const pActor = ScriptActors::GetInstance().Find(Line.m_Group, Index); ++Index)
        {
            Fitting.push_back(dynamic_cast<CActorModelBase*>(pActor));
        }
    }
    else
    {
        for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
        {
            Fitting.push_back(dynamic_cast<CActorModelBase*>(Actor.get()));
        }
    }

    std::erase_if(Fitting, [&IsMeant](const CActorModelBase* pActor) { return !IsMeant(pActor); });

    return static_cast<size_t>(Line.m_Number) < Fitting.size() ? Fitting[static_cast<size_t>(Line.m_Number)] : nullptr;
}

EventActors::Guest* EventActors::FindGuest(const CActor::Handle& Which) noexcept
{
    const auto Found = std::ranges::find_if(m_Guests, [&Which](const Guest& Who) { return Who.m_Actor == Which; });

    return Found != m_Guests.end() ? &*Found : nullptr;
}

/** @brief The end of the case 46 of 0x140378370 (read). */
void EventActors::Invite(CActorModelBase& Actor, const std::string& Model)
{
    if (FindGuest(Actor.GetHandle()) != nullptr)
    {
        return;
    }

    const tp::mot::MotionChannel* const pBody = Actor.GetMotion().GetChannel(Channel_Body);
    const tp::mot::MotionPlayer* const pMotion = pBody != nullptr ? pBody->GetCurrent() : nullptr;

    Guest& New = m_Guests.emplace_back();
    New.m_Actor = Actor.GetHandle();
    New.m_Before = Actor.GetMatrix();
    New.m_FrameBefore = pMotion != nullptr ? pMotion->GetFrame() : 0.0f;
    New.m_bHadPhysics = Actor.GetPhysics().IsEnabled();
    New.m_Packages = Actor.GetMotion().GetMotions().GetPackageCount();

    // 35 and 36: whether they are there at all. Until their first cut nobody sees who was not (inferred).
    if (CompanionMan& Companions = CompanionMan::GetInstance(); Companions.Find(CompanionMan::Who::Kaine) == &Actor)
    {
        New.m_bIsKaine = true;
        New.m_bWasPresent = Companions.IsPresent(CompanionMan::Who::Kaine);
        Companions.SetPresent(CompanionMan::Who::Kaine, true);
        Actor.SetShown(New.m_bWasPresent);
    }

    Actor.SetMovedByScene(true);
    Actor.GetPhysics().SetEnabled(true);
    Actor.GetMotion().StopUpperChannels();
    AddMotions(Actor, Model);
    capgras::Log("%s of the map takes part in a scene", Actor.GetModelName().c_str());
}

/** @brief How the lines of a block leave somebody. In the cases 46 and that of MOTION of 0x140378370 (read). */
void EventActors::FindEnd(Role& Part, const EventBlock& Block)
{
    const CActorModelBase* const pActor = GetActor(Part);

    if (pActor == nullptr)
    {
        return;
    }

    const CMatrix Place = Part.m_pLine->m_Place.GetMatrix();
    Part.m_LastMotion = FindMotion(*pActor, Part.m_pLine->m_Motion);
    Part.m_End = Place;

    for (const EventMotion& Line : Block.m_Motions)
    {
        const bool IsMeant = !Line.m_bIsAdded && Line.IsFor(Part.m_pLine->m_Name, Part.m_pLine->m_Number);
        const MotionStart Start = IsMeant ? GetMotionStart(Part, Line) : MotionStart();

        if (Start.m_Motion == MotionPackages::kNoMotion)
        {
            continue;
        }

        Part.m_LastMotion = Start.m_Motion;

        if (Start.m_Root == EventMotion::Root::AtFirstSample)
        {
            Part.m_End = Place * pActor->GetMotion().GetMotions().Get(Start.m_Motion).GetStartMatrix();
        }
        else if (Start.m_Root == EventMotion::Root::MovesFromFirst)
        {
            Part.m_End = Place * pActor->GetMotion().GetEndMatrix(Start.m_Motion);
        }
    }

    if (Guest* const pGuest = FindGuest(Part.m_Actor))
    {
        pGuest->m_LastMotion = Part.m_LastMotion;
        pGuest->m_End = Part.m_End;
    }
}

void EventActors::Create(const EventSceneText& Text)
{
    m_Paths.Open();

    const auto CreateBlock = [this, &Text](const EventBlock& Block)
    {
        const bool IsLast = &Block == &Text.m_Scene || &Block == &Text.m_Cuts.back();
        std::vector<Role>& Roles = m_Roles[&Block];

        for (const EventModel& Line : Block.m_Models)
        {
            Role& New = Roles.emplace_back();
            New.m_pLine = &Line;
            New.m_bGoesOver = IsLast && IsPlayersPart(Line.m_Name);
            New.m_bHasAddedMotion = std::ranges::any_of(Block.m_Motions, [&Line](const EventMotion& Other)
                                                        { return Other.m_bIsAdded && Other.IsFor(Line.m_Name, Line.m_Number); });

            if (CActorModelBase* const pGuest = FindInMap(Line))
            {
                Invite(*pGuest, Line.m_Name);
                New.m_bIsOfMap = true;
                New.m_Actor = pGuest->GetHandle();
            }
            else
            {
                const auto [Actor, IsNew] = m_Actors.try_emplace({ Line.m_Name, Line.m_Number });

                if (IsNew)
                {
                    const CActorModelBase* const pActor = CreateActor(Line.m_Name);
                    Actor->second = pActor != nullptr ? pActor->GetHandle() : CActor::Handle();
                }

                New.m_Actor = Actor->second;
            }

            FindEnd(New, Block);
        }
    };

    m_Roles.clear();
    CreateBlock(Text.m_Scene);
    std::ranges::for_each(Text.m_Cuts, CreateBlock);

    m_PartsBefore.clear();

    for (const auto& [pBlock, Roles] : m_Roles)
    {
        for (const Role& Part : Roles)
        {
            const CActorModelBase* const pActor = GetActor(Part);
            const auto IsIt = [&Part](const auto& Known) { return Known.first == Part.m_Actor; };

            if (pActor != nullptr && std::ranges::none_of(m_PartsBefore, IsIt))
            {
                m_PartsBefore.emplace_back(Part.m_Actor, pActor->GetShownParts());
            }
        }
    }
}

void EventActors::Finish(const EventSceneText& Text, bool IsSkipped)
{
    for (const Guest& Who : m_Guests)
    {
        if (CActor* const pActor = CActor::Find(Who.m_Actor))
        {
            pActor->SetMovedByScene(false);
            pActor->SetShown(true);
        }

        if (Who.m_bIsKaine)
        {
            CompanionMan::GetInstance().SetPresent(CompanionMan::Who::Kaine, Who.m_bWasPresent);
        }
    }

    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr)
    {
        return;
    }

    pPlayer->LeaveScene();
    pPlayer->SetShown(true);
    snow::PlayableManager::GetInstance().SetWeaponCarrier(nullptr, false);
    snow::PlayableManager::GetInstance().SetWeaponShownByScene(true);

    // Whoever has played them last.
    const Role* pLast = nullptr;

    for (size_t Cut = Text.m_Cuts.size(); Cut-- > 0 && pLast == nullptr;)
    {
        const std::vector<Role>& Roles = m_Roles[&Text.m_Cuts[Cut]];
        const auto Found = std::ranges::find_if(Roles, [](const Role& Part) { return IsPlayersPart(Part.m_pLine->m_Name); });
        pLast = Found != Roles.end() ? &*Found : nullptr;
    }

    if (const CActorModelBase* const pOther = pLast != nullptr ? GetActor(*pLast) : nullptr)
    {
        const tp::mot::MotionChannel* const pBody = pOther->GetMotion().GetChannel(Channel_Body);
        const tp::mot::MotionPlayer* const pMotion = pBody != nullptr ? pBody->GetCurrent() : nullptr;
        const std::string Motion = pOther->GetMotion().GetMotions().GetName(pLast->m_LastMotion);

        pPlayer->StandLike(IsSkipped ? pLast->m_End : pOther->GetMatrix(), Motion, pMotion != nullptr ? pMotion->GetFrame() : 0.0f);

        const CVector Place = pPlayer->GetPosition();
        capgras::Log("the player goes on at (%.2f %.2f %.2f), after %s and its motion %s", Place.m_X, Place.m_Y, Place.m_Z,
                     pLast->m_pLine->m_Name.c_str(), Motion.c_str());
    }
}

/** @brief The idle motion of a model that libtp moves, by one of three names; else its first. In 0x140396140 (read). */
static int32_t FindIdle(const ActorMotion& Motion)
{
    static constexpr const char* kNames[] = { "_idle_lp", "_idle1_lp", "_idle" };

    for (const char* const pName : kNames)
    {
        if (const int32_t Found = Motion.IsNew() ? Motion.Find(pName) : MotionPackages::kNoMotion; Found != MotionPackages::kNoMotion)
        {
            return Found;
        }
    }

    return 0;
}

void EventActors::Remove(bool IsSkipped)
{
    for (const Guest& Who : m_Guests)
    {
        auto* const pActor = dynamic_cast<CActorModelBase*>(CActor::Find(Who.m_Actor));

        if (pActor == nullptr)
        {
            continue;
        }

        // Whoever is played goes on by themselves.
        const bool IsPlayer = (pActor->GetKind() & CActor::Kind_Player) != 0;
        pActor->SetMovedByScene(false);
        pActor->GetPhysics().SetEnabled(Who.m_bHadPhysics);
        pActor->GetMotion().SetBelowBoneMoved(Channel_Body, "Head", true);

        if (!IsPlayer)
        {
            pActor->GetMotion().StopUpperChannels();
        }

        if (IsSkipped && !IsPlayer)
        {
            pActor->Play(Channel_Body, { .m_Motion = Who.m_LastMotion, .m_bLoops = true });
            pActor->PlaceAt(Who.m_End, false);
        }

        if (pActor->GetMotion().KeepFirstMotions(Who.m_Packages) && !IsPlayer)
        {
            pActor->Play(Channel_Body, { .m_Motion = FindIdle(pActor->GetMotion()), .m_bLoops = true });
        }
    }

    for (const auto& [Name, Which] : m_Actors)
    {
        if (CActor* const pActor = CActor::Find(Which))
        {
            ActorMan::GetInstance().Remove(*pActor);
        }
    }

    m_PartsBefore.clear();
    m_Guests.clear();
    m_Actors.clear();
    m_Roles.clear();
    m_Files.clear();
    m_Paths.Clear();
    m_Materials.clear();
}

CActorModelBase* EventActors::GetActor(const Role& Part) noexcept
{
    return dynamic_cast<CActorModelBase*>(CActor::Find(Part.m_Actor));
}

EventActors::Role* EventActors::FindRole(const EventBlock& Block, const std::string& Model, int32_t Number)
{
    const auto Roles = m_Roles.find(&Block);

    if (Roles == m_Roles.end())
    {
        return nullptr;
    }

    const auto Found = std::ranges::find_if(Roles->second, [&Model, Number](const Role& Part)
                                            { return Part.m_pLine->m_Name == Model && Part.m_pLine->m_Number == Number; });

    return Found != Roles->second.end() ? &*Found : nullptr;
}

CActorModelBase* EventActors::Find(const EventBlock& Block, const std::string& Model, int32_t Number) const
{
    const Role* const pPart = const_cast<EventActors*>(this)->FindRole(Block, Model, Number);

    return pPart != nullptr ? GetActor(*pPart) : nullptr;
}

void EventActors::Add(const EventCutMaterial& Command, int32_t Cut, const EventCurves& Curves)
{
    const EventMaterialCurves* const pCurves = Command.m_bHasCurve != 0 ? Curves.FindMaterial(Command.m_Curve.Get()) : nullptr;
    m_Materials.push_back({ &Command, pCurves, Cut });
}

/** @brief Whole frames since the cut began: 0x14039B370 (read). */
static float GetWholeFrame(float Seconds) noexcept
{
    static constexpr float kAlmost = 0.01f; // of a frame

    return std::trunc(Seconds * kFramesPerSecond + kAlmost);
}

/** @brief The frame up to which things are due. 0x140397930 (read). */
static float GetDueFrame(float Seconds) noexcept
{
    static constexpr float kLate = 0.1f; // 0x140D4F044, of a frame

    return std::max(Seconds * kFramesPerSecond - kLate, 0.0f);
}

/** @brief A constant has other values for a time, and then those of its material again. The end of 0x140397930 (read). */
void EventActors::SetMaterials(const EventBlock& Block, const Moment& At)
{
    const float Frame = GetDueFrame(At.m_Now);

    for (MaterialEntry& Entry : m_Materials)
    {
        const EventCutMaterial& Command = *Entry.m_pCommand;
        const char* const pModel = Command.m_Model.Get();
        const bool IsMeant = Entry.m_Cut == At.m_Cut && pModel != nullptr;
        const bool IsOn = Command.m_StartFrame <= Frame && Frame <= Command.m_EndFrame;

        if (!IsMeant || (!IsOn && !Entry.m_bIsSet))
        {
            continue;
        }

        CActorModelBase* const pActor = Find(Block, MakeLower(pModel), Command.m_ModelNumber);
        const bool IsNamed = Command.m_Target == EventCutMaterial::Target::Named;
        const bool IsRimLight = Command.m_Target == EventCutMaterial::Target::RimLight;
        const char* const pName = IsNamed ? Command.m_Name.Get() : IsRimLight ? "gMaterialRimLightScale" : "gMaterialReflectorScale";

        if (pActor == nullptr || pActor->GetMesh() == nullptr || pName == nullptr)
        {
            continue;
        }

        Entry.m_bIsSet = IsOn;

        if (!IsOn)
        {
            pActor->GetMesh()->ResetMaterialValue(pName, Command.m_Material.Get());
            continue;
        }

        std::array<float, std::size(Command.m_Values)> Values = {};
        std::ranges::copy(Command.m_Values, Values.begin());

        for (size_t Index = 0; Entry.m_pCurves != nullptr && Index < Values.size(); ++Index)
        {
            Values[Index] = Entry.m_pCurves->m_Curves[Index].Evaluate(GetWholeFrame(At.m_TimeInCut) - Command.m_StartFrame);
        }

        pActor->GetMesh()->SetMaterialValue(pName, Values, Command.m_Material.Get());
    }
}

/** @brief The case 3 of the switches in 0x140397930, from 0x14039ABF0 on (read). */
void EventActors::RunShaders(const EventBlock& Block, const Moment& At) const
{
    const float Frame = GetDueFrame(At.m_Now);

    for (const EventShader& Line : Block.m_Shaders)
    {
        CActorModelBase* const pActor = Line.m_StartFrame <= Frame ? Find(Block, Line.m_Model, Line.m_Number) : nullptr;

        if (pActor == nullptr)
        {
            continue;
        }

        const float Share = Line.m_ChangeFrames > 0.0f ? std::min((Frame - Line.m_StartFrame) / Line.m_ChangeFrames, 1.0f) : 1.0f;

        if (Line.m_bIsVisible || Share >= 1.0f)
        {
            pActor->SetShown(Line.m_bIsVisible);
        }

        pActor->SetOpacity(Line.m_bIsVisible ? Share : 1.0f - Share);

        // Their clock is set as they begin. That the number is this constant is inferred, from its use in the shaders.
        const bool IsBeginning = At.m_bIsFirst || Line.m_StartFrame > GetDueFrame(At.m_Before);

        if (IsBeginning && Line.m_ShaderSeconds >= 0.0f && pActor->GetMesh() != nullptr)
        {
            const float Birth = At.m_ShaderTime - Line.m_ShaderSeconds;
            pActor->GetMesh()->SetMaterialValue("gOffsetTime", { &Birth, 1 });
        }
    }
}

/** @brief In 0x140397930, from 0x14039B370 on (read). */
void EventActors::Dissolve(const EventBlock& Block, const Moment& At) const
{
    for (const EventDissolve& Line : Block.m_Dissolves)
    {
        CActorModelBase* const pActor = Find(Block, Line.m_Model, Line.m_Number);

        if (pActor == nullptr)
        {
            continue;
        }

        DissolveBall Ball = Line.m_Ball;
        Ball.m_Radius = snow::CurveManager::GetInstance().Get(Line.m_Curve, GetWholeFrame(At.m_TimeInCut));

        if (!Line.m_bIsAbsolute)
        {
            const CVector Place = pActor->GetPosition();
            Ball.m_Center[0] += Place.m_X;
            Ball.m_Center[1] += Place.m_Y;
            Ball.m_Center[2] += Place.m_Z;
        }

        pActor->SetDissolveBall(Ball);
    }
}

void EventActors::BeginBlock(const EventBlock& Block)
{
    for (Role& Part : m_Roles[&Block])
    {
        CActorModelBase* const pActor = GetActor(Part);

        if (pActor == nullptr)
        {
            continue;
        }

        pActor->SetShown(true);
        pActor->GetPhysics().SetEnabled(Part.m_pLine->m_bSwings);
        pActor->GetPhysics().RequestReset(true);

        if (!Part.m_bIsOfMap)
        {
            pActor->SetThrowsLampShadow(Part.m_pLine->m_bThrowsLampShadow);
        }

        pActor->GetMotion().SetBelowBoneMoved(Channel_Body, "Head", !Part.m_bHasAddedMotion);

        if (const int32_t Motion = FindMotion(*pActor, Part.m_pLine->m_Motion); !Part.m_bIsOfMap && Motion != MotionPackages::kNoMotion)
        {
            pActor->Play(Channel_Body, { Motion });
            pActor->AdvanceInScene(0.0f);
        }
    }

    // Whoever is played is only seen in a cut that says so, even if they act in it.
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->SetShown(false);
    }

    HandWeapon(Block);
}

/** @brief The player's weapon goes to whoever plays them in this block, if they do not do it themselves. In 0x14039C2E0 (read). */
void EventActors::HandWeapon(const EventBlock& Block)
{
    snow::PlayableManager& Players = snow::PlayableManager::GetInstance();

    for (const Role& Part : m_Roles[&Block])
    {
        if (!IsPlayersPart(Part.m_pLine->m_Name) || GetActor(Part) == nullptr)
        {
            continue;
        }

        const bool IsThemselves = Part.m_bIsOfMap;
        Players.SetWeaponCarrier(IsThemselves ? nullptr : GetActor(Part), Part.m_bGoesOver || Block.m_bIsLast);
        WeaponMan::GetInstance().RequestReset(true);

        if (IsThemselves)
        {
            return;
        }
    }
}

void EventActors::EndBlock(const EventBlock& Block)
{
    for (const Role& Part : m_Roles[&Block])
    {
        if (CActorModelBase* const pActor = GetActor(Part))
        {
            pActor->SetShown(Part.m_bIsOfMap);
            pActor->GetMotion().StopUpperChannels();

            if (pActor->GetMesh() != nullptr)
            {
                pActor->GetMesh()->ResetMaterialValues();
            }
        }
    }
}

// ---- To another cut, past those between ------------------------------------------------------------------------------------------------

EventActors::Role* EventActors::FindRoleBefore(const EventSceneText& Text, int32_t Cut, const EventActorLine& Who)
{
    for (int32_t Index = Cut - 1; Index >= 0; --Index)
    {
        if (Role* const pRole = FindRole(Text.m_Cuts[static_cast<size_t>(Index)], Who.m_Model, Who.m_Number))
        {
            return pRole;
        }
    }

    return FindRole(Text.m_Scene, Who.m_Model, Who.m_Number);
}

/** @brief Whoever has no motion in the cut goes on with the last one that they began. */
void EventActors::CatchUpMotions(const EventSceneText& Text, int32_t Cut, const EventPast& Past)
{
    std::vector<CActor::Handle> Done;

    for (auto Motion = Past.m_Motions.rbegin(); Motion != Past.m_Motions.rend(); ++Motion)
    {
        const Role* const pPart = FindRoleBefore(Text, Cut, *Motion);
        CActorModelBase* const pActor = pPart != nullptr ? GetActor(*pPart) : nullptr;
        const bool IsOfLine = Motion->m_pLine == nullptr;

        // Those of the map do not begin a cut with the motion of their line.
        if (pActor == nullptr || std::ranges::find(Done, pPart->m_Actor) != Done.end() || (IsOfLine && pPart->m_bIsOfMap))
        {
            continue;
        }

        const MotionStart Start = IsOfLine ? MotionStart{ FindMotion(*pActor, Motion->m_Name) } : GetMotionStart(*pPart, *Motion->m_pLine);

        if (Start.m_Motion == MotionPackages::kNoMotion)
        {
            continue;
        }

        tp::mot::MotionOrder Order;
        Order.m_Motion = Start.m_Motion;
        Order.m_bLoops = !IsOfLine && Motion->m_pLine->m_bLoops;
        Order.m_Start = tp::mot::MotionOrder::Start::AnewInPlace;
        Order.m_Speed = IsOfLine ? 1.0f : Motion->m_pLine->m_Speed;

        // It stays at its last frame, or begins again there.
        const auto Last = static_cast<float>(std::max(pActor->GetMotion().GetMotions().Get(Start.m_Motion).GetFrameCount() - 1, 0));
        const float Frame = Start.m_Frame + Motion->m_Seconds * kFramesPerSecond * Order.m_Speed;
        Order.m_Frame = Order.m_bLoops && Last > 0.0f ? std::fmod(Frame, Last) : std::min(Frame, Last);

        pActor->Play(Channel_Body, Order);
        pActor->AdvanceInScene(0.0f);
        Done.push_back(pPart->m_Actor);
    }
}

/** @brief Those of the map are seen in cuts that do not name them, too, where the last one has left them. */
void EventActors::CatchUpGuests(const EventSceneText& Text, int32_t Cut)
{
    for (const Guest& Who : m_Guests)
    {
        auto* const pActor = dynamic_cast<CActorModelBase*>(CActor::Find(Who.m_Actor));
        const Role* pLast = nullptr;

        for (int32_t Index = Cut - 1; Index >= 0 && pLast == nullptr; --Index)
        {
            const std::vector<Role>& Roles = m_Roles[&Text.m_Cuts[static_cast<size_t>(Index)]];
            const auto Found = std::ranges::find(Roles, Who.m_Actor, &Role::m_Actor);
            pLast = Found != Roles.end() ? &*Found : nullptr;
        }

        if (pActor == nullptr)
        {
            continue;
        }

        pActor->PlaceAt(pLast != nullptr ? pLast->m_End : Who.m_Before, false);
        pActor->SetShown(pLast != nullptr || !Who.m_bIsKaine || Who.m_bWasPresent);
    }
}

/** @brief How much is there of the scene's own ones: they keep that from cut to cut. */
void EventActors::CatchUpOpacity(const EventSceneText& Text, int32_t Cut) const
{
    for (const auto& [Name, Which] : m_Actors)
    {
        if (auto* const pActor = dynamic_cast<CActorModelBase*>(CActor::Find(Which)))
        {
            pActor->SetOpacity(1.0f);
            pActor->SetDissolveBall({});
        }
    }

    for (int32_t Index = 0; Index < Cut; ++Index)
    {
        const EventBlock& Block = Text.m_Cuts[static_cast<size_t>(Index)];

        for (const EventShader& Line : Block.m_Shaders)
        {
            if (CActorModelBase* const pActor = Find(Block, Line.m_Model, Line.m_Number))
            {
                pActor->SetOpacity(Line.m_bIsVisible ? 1.0f : 0.0f);
            }
        }

        const auto Length = static_cast<float>(Block.m_Camera.m_Length);
        Dissolve(Block, { .m_Cut = Index + 1, .m_Now = Length, .m_TimeInCut = Length });
    }
}

void EventActors::CatchUp(const EventSceneText& Text, int32_t Cut, const EventPast& Past)
{
    snow::PlayableManager& Players = snow::PlayableManager::GetInstance();

    // Each cut begins as if it had never been.
    for (auto& [pBlock, Roles] : m_Roles)
    {
        for (Role& Part : Roles)
        {
            Part.m_Kept = CMatrix();
            Part.m_bRootMoves = false;
        }
    }

    for (const auto& [Which, Parts] : m_PartsBefore)
    {
        if (auto* const pActor = dynamic_cast<CActorModelBase*>(CActor::Find(Which)))
        {
            pActor->SetShownParts(Parts);
        }
    }

    Players.SetWeaponShownByScene(true);
    Players.SetWeaponCarrier(nullptr, false);

    for (const EventShow& Line : Past.m_Parts)
    {
        const Role* const pPart = FindRoleBefore(Text, Cut, Line);

        if (CActorModelBase* const pActor = pPart != nullptr ? GetActor(*pPart) : nullptr)
        {
            Show(*pActor, Line);
        }
    }

    CatchUpMotions(Text, Cut, Past);
    CatchUpGuests(Text, Cut);
    CatchUpOpacity(Text, Cut);

    for (int32_t Index = 0; Index < Cut; ++Index)
    {
        HandWeapon(Text.m_Cuts[static_cast<size_t>(Index)]);
    }
}

// ---- While a cut runs -------------------------------------------------------------------------------------------------------------------

/** @brief Its line places it, then where its motion begins; the motion goes on after that. 0x140397930 (read). */
/**
 * @brief Where its line has it, in what an animation says, where its motion begins. In 0x140397930 (read); that the animation goes by the
 * time in the cut is inferred.
 */
void EventActors::Place(Role& Part, float Now, float Seconds) const
{
    CActorModelBase* const pActor = GetActor(Part);

    if (pActor == nullptr)
    {
        return;
    }

    CMatrix Moved;
    m_Paths.GetMatrix(Part.m_pLine->m_PathFile, Part.m_pLine->m_PathStart + Now, Moved);

    const EventPlace& Line = Part.m_pLine->m_Place;
    const bool HasSize = Line.m_Scale.m_X != 0.0f || Line.m_Scale.m_Y != 0.0f || Line.m_Scale.m_Z != 0.0f;

    pActor->PlaceAt(Line.GetMatrix() * Moved * Part.m_Kept, false);
    pActor->SetModelScale(HasSize ? Line.m_Scale : CVector(1.0f, 1.0f, 1.0f));
    pActor->AdvanceInScene(Seconds);

    if (Part.m_bRootMoves)
    {
        // The way of the step comes turned into the world, and goes on from where the actor has come to by itself.
        const CMatrix& Here = pActor->GetMatrix();
        const CVector Way = pActor->GetMotion().GetRootStep(Channel_Body).GetColumn(tp::K_MATH::kTranslationColumn);
        CMatrix Step;
        Step.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(tp::K_MATH::Inverse(Here), pActor->GetPosition() + Way));
        Part.m_Kept = Part.m_Kept * Step;
    }
}

/** @brief The end of 0x140397930 (read), where the motions are. */
void EventActors::Play(Role& Part, const EventMotion& Line, float BlockLength)
{
    static constexpr float kBlendBack = 0.2f; // 0x140ABEBE4

    CActorModelBase* const pActor = GetActor(Part);
    const MotionStart Start = GetMotionStart(Part, Line);

    if (Start.m_Motion == MotionPackages::kNoMotion)
    {
        capgras::Log("an actor of a scene, %s, has no motion %s", Line.m_Model.c_str(), Line.m_Motion.c_str());
        return;
    }

    tp::mot::MotionOrder Order;
    Order.m_Motion = Start.m_Motion;
    Order.m_BlendTime = Start.m_Root == EventMotion::Root::WhereItWas && Line.m_BlendSeconds == 0.0f ? kBlendBack : Line.m_BlendSeconds;
    Order.m_BlendTime = std::clamp(BlockLength - Line.m_Start, 0.0f, Order.m_BlendTime);
    Order.m_bLoops = Line.m_bLoops;
    Order.m_Start = tp::mot::MotionOrder::Start::AnewInPlace;
    Order.m_Speed = Line.m_Speed;
    Order.m_Frame = Start.m_Frame;

    pActor->Play(Line.m_bIsAdded ? Channel_Added : Channel_Body, Order);
    pActor->AdvanceInScene(0.0f);
    Part.m_bRootMoves = false;

    if (Line.m_bIsAdded)
    {
        return;
    }

    const Guest* const pGuest = FindGuest(Part.m_Actor);

    if (Start.m_Root == EventMotion::Root::AtFirstSample || Start.m_Root == EventMotion::Root::MovesFromFirst)
    {
        Part.m_Kept = pActor->GetMotion().GetMotions().Get(Start.m_Motion).GetStartMatrix();
        pActor->PlaceAt(Part.m_Kept, false);
    }
    else if (Start.m_Root == EventMotion::Root::WhereItWas && pGuest != nullptr)
    {
        Part.m_Kept = pGuest->m_Before;
        pActor->PlaceAt(Part.m_Kept, false);
    }

    Part.m_bRootMoves = Start.m_Root == EventMotion::Root::Moves || Start.m_Root == EventMotion::Root::MovesFromFirst;
}

bool IsEventDue(float Start, float Now, float Before, bool IsFirst) noexcept
{
    static constexpr float kBeginning = 1.1920929e-07f; // 0x140AC7310

    return (IsFirst && Start <= kBeginning) || (Start > Before && Start <= Now);
}

void EventActors::Show(CActorModelBase& Actor, const EventShow& Line)
{
    static constexpr int32_t kWeapon = 0; // of the parts of a player

    if (Line.m_Parts == kWeapon && IsPlayersPart(Line.m_Model))
    {
        snow::PlayableManager::GetInstance().SetWeaponShownByScene(Line.m_bIsOn);
    }
    else if (Line.m_Parts == EventShow::kWhole)
    {
        Actor.SetShown(Line.m_bIsOn);
    }
    else
    {
        Actor.ShowParts(static_cast<uint32_t>(Line.m_Parts), Line.m_bIsOn);
    }
}

void EventActors::Run(const EventBlock& Block, const Moment& At)
{
    for (Role& Part : m_Roles[&Block])
    {
        Place(Part, At.m_Now, At.m_bIsFirst ? 0.0f : At.m_Now - At.m_Before);
    }

    // All that have been due so far, one after the other: the last one says how it is.
    const float Frame = GetDueFrame(At.m_Now);

    for (const EventShow& Line : Block.m_Shows)
    {
        CActorModelBase* const pActor = Line.m_Frame <= Frame ? Find(Block, Line.m_Model, Line.m_Number) : nullptr;

        if (pActor != nullptr)
        {
            Show(*pActor, Line);
        }
    }

    for (const EventMotion& Line : Block.m_Motions)
    {
        const bool IsDue = IsEventDue(Line.m_Start, At.m_Now, At.m_Before, At.m_bIsFirst);
        Role* const pPart = IsDue ? FindRole(Block, Line.m_Model, Line.m_Number) : nullptr;

        if (pPart != nullptr)
        {
            Play(*pPart, Line, static_cast<float>(Block.m_Camera.m_Length));
        }
    }

    RunShaders(Block, At);
    Dissolve(Block, At);
    SetMaterials(Block, At);
}
