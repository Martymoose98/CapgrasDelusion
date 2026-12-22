#include "game/EventActors.h"

#include <algorithm>
#include <cctype>
#include <initializer_list>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/AssetManager.h"
#include "game/CScriptMan.h"
#include "game/TaskSound.h"
#include "libtp/fwk/ResourceManager.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::fnd::SharedHandle;
using tp::mot::MotionPackages;
using tp::res::ResourcePack;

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

// ---- Files ------------------------------------------------------------------------------------------------------------------------------

static SharedHandle<ResourcePack> LoadIfThere(const std::string& Name)
{
    tp::res::AssetArchiveContainer& Archives = tp::fwk::ResourceManager::GetInstance().GetLoader().GetArchives();
    const bool IsThere = Archives.Find(tp::fnd::HashTextPtr(Name.c_str())).m_pFile != nullptr;

    return IsThere ? AssetManager::GetInstance().Load(AssetManager::Owner::EventScene, Name.c_str()) : SharedHandle<ResourcePack>();
}

/** @brief The first of several that is there. */
static SharedHandle<ResourcePack> LoadFirst(std::initializer_list<std::string> Names)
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
    Files.m_Model = LoadFirst({ Own, "snow/chara/" + Name, "snow/obj/" + Name, "snow/weapon/" + Name });
    Files.m_Motions = LoadIfThere(Own + "_cmpl");

    // Faces go by the voices; not every scene has them in English.
    const bool IsEnglish = TaskSound::GetInstance().HasEnglishVoices();
    Files.m_FaceMotions = IsEnglish ? LoadFirst({ Own + "_f_en_cmpl", Own + "_f_jp_cmpl" }) : LoadIfThere(Own + "_f_jp_cmpl");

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

    for (const SharedHandle<ResourcePack>& Motions : { Files->second.m_Motions, Files->second.m_FaceMotions })
    {
        if (Motions && Motions->IsReady() && !pActor->GetMotion().AddMotions(*Motions))
        {
            capgras::Log("there is no room for the motions %s", Motions->GetName().GetText());
        }
    }

    pActor->SetMovedByScene(true);
    pActor->SetShown(false);

    return pActor;
}

void EventActors::Create(const EventSceneText& Text)
{
    const auto CreateBlock = [this](const EventBlock& Block)
    {
        std::vector<Role>& Roles = m_Roles[&Block];

        for (const EventModel& Line : Block.m_Models)
        {
            const auto [Actor, IsNew] = m_Actors.try_emplace({ Line.m_Name, Line.m_Number });

            if (IsNew)
            {
                const CActorModelBase* const pActor = CreateActor(Line.m_Name);
                Actor->second = pActor != nullptr ? pActor->GetHandle() : CActor::Handle();
            }

            Role& New = Roles.emplace_back();
            New.m_pLine = &Line;
            New.m_Actor = Actor->second;
            New.m_bHasAddedMotion = std::ranges::any_of(Block.m_Motions, [&Line](const EventMotion& Other)
                                                        { return Other.m_bIsAdded && Other.IsFor(Line.m_Name, Line.m_Number); });
        }
    };

    m_Roles.clear();
    CreateBlock(Text.m_Scene);
    std::ranges::for_each(Text.m_Cuts, CreateBlock);
}

void EventActors::Remove(void)
{
    for (const auto& [Name, Which] : m_Actors)
    {
        if (CActor* const pActor = CActor::Find(Which))
        {
            ActorMan::GetInstance().Remove(*pActor);
        }
    }

    m_Actors.clear();
    m_Roles.clear();
    m_Files.clear();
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

/** @brief By the whole name; else by what stands behind the first "_". In 0x140378370 (read). */
static int32_t FindMotion(const CActorModelBase& Actor, const std::string& Name)
{
    const int32_t Motion = Actor.GetMotion().Find(Name);
    const size_t Mark = Name.find('_');

    return Motion == MotionPackages::kNoMotion && Mark != std::string::npos ? Actor.GetMotion().Find(Name.substr(Mark)) : Motion;
}

/** @brief The end of 0x140397930 (read). Retail does it anew in every frame of the time that the command names. */
void EventActors::SetMaterials(const EventBlock& Block, int32_t Cut) const
{
    for (const auto& [pCommand, Other] : m_Materials)
    {
        const char* const pModel = pCommand->m_Model.Get();
        const bool IsMeant = Other == Cut && pModel != nullptr;
        CActorModelBase* const pActor = IsMeant ? Find(Block, MakeLower(pModel), pCommand->m_ModelNumber) : nullptr;

        if (pActor == nullptr || pActor->GetMesh() == nullptr)
        {
            continue;
        }

        if (pCommand->m_StartFrame > 0.0f || pCommand->m_bHasCurve != 0)
        {
            capgras::NotBuilt(0x14084E200, "materials that change while a cut runs");
        }

        const bool IsNamed = pCommand->m_Target == EventCutMaterial::Target::Named;
        const bool IsRimLight = pCommand->m_Target == EventCutMaterial::Target::RimLight;
        const char* const pName = IsNamed ? pCommand->m_Name.Get() : IsRimLight ? "gMaterialRimLightScale" : "gMaterialReflectorScale";

        if (pName != nullptr)
        {
            pActor->GetMesh()->SetMaterialValue(pName, pCommand->m_Values, pCommand->m_Material.Get());
        }
    }
}

void EventActors::BeginBlock(const EventBlock& Block, int32_t Cut)
{
    SetMaterials(Block, Cut);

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
        pActor->GetMotion().SetBelowBoneMoved(Channel_Body, "Head", !Part.m_bHasAddedMotion);

        if (const int32_t Motion = FindMotion(*pActor, Part.m_pLine->m_Motion); Motion != MotionPackages::kNoMotion)
        {
            pActor->Play(Channel_Body, { Motion });
            pActor->PrepareExecute(0.0f);
        }
    }
}

void EventActors::EndBlock(const EventBlock& Block)
{
    for (const Role& Part : m_Roles[&Block])
    {
        if (CActorModelBase* const pActor = GetActor(Part))
        {
            pActor->SetShown(false);
            pActor->GetMotion().StopUpperChannels();

            if (pActor->GetMesh() != nullptr)
            {
                pActor->GetMesh()->ResetMaterialValues();
            }
        }
    }
}

// ---- While a cut runs -------------------------------------------------------------------------------------------------------------------

/** @brief Its line places it, then where its motion begins; the motion goes on after that. 0x140397930 (read). */
void EventActors::Place(Role& Part, float Seconds) const
{
    CActorModelBase* const pActor = GetActor(Part);

    if (pActor == nullptr)
    {
        return;
    }

    if (!Part.m_pLine->m_PathFile.empty())
    {
        capgras::NotBuilt(0x140396830, "actors of a scene that an animation moves");
    }

    const EventPlace& Line = Part.m_pLine->m_Place;
    const bool HasSize = Line.m_Scale.m_X != 0.0f || Line.m_Scale.m_Y != 0.0f || Line.m_Scale.m_Z != 0.0f;

    pActor->PlaceAt(Line.GetMatrix() * Part.m_Kept, false);
    pActor->SetModelScale(HasSize ? Line.m_Scale : CVector(1.0f, 1.0f, 1.0f));
    pActor->PrepareExecute(Seconds);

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
void EventActors::Play(Role& Part, const EventMotion& Line, float BlockLength) const
{
    static constexpr float kBlendBack = 0.2f; // 0x140ABEBE4

    CActorModelBase* const pActor = GetActor(Part);
    const int32_t Motion = pActor != nullptr ? FindMotion(*pActor, Line.m_Motion) : MotionPackages::kNoMotion;

    if (Motion == MotionPackages::kNoMotion)
    {
        capgras::Log("an actor of a scene, %s, has no motion %s", Line.m_Model.c_str(), Line.m_Motion.c_str());
        return;
    }

    tp::mot::MotionOrder Order;
    Order.m_Motion = Motion;
    Order.m_BlendTime = Line.m_Root == EventMotion::Root::WhereItWas && Line.m_BlendSeconds == 0.0f ? kBlendBack : Line.m_BlendSeconds;
    Order.m_BlendTime = std::clamp(BlockLength - Line.m_Start, 0.0f, Order.m_BlendTime);
    Order.m_bLoops = Line.m_bLoops;
    Order.m_Start = tp::mot::MotionOrder::Start::AnewInPlace;
    Order.m_Speed = Line.m_Speed;
    Order.m_Frame = Line.m_Frame;

    pActor->Play(Line.m_bIsAdded ? Channel_Added : Channel_Body, Order);
    pActor->PrepareExecute(0.0f);
    Part.m_bRootMoves = false;

    if (Line.m_bIsAdded)
    {
        return;
    }

    if (Line.m_Root == EventMotion::Root::AtFirstSample || Line.m_Root == EventMotion::Root::MovesFromFirst)
    {
        Part.m_Kept = pActor->GetMotion().GetMotions().Get(Motion).GetStartMatrix();
        pActor->PlaceAt(Part.m_Kept, false);
    }
    else if (Line.m_Root == EventMotion::Root::WhereItWas)
    {
        capgras::NotBuilt(0x140397930, "an actor of the map that plays in a scene where it stood before");
    }

    Part.m_bRootMoves = Line.m_Root == EventMotion::Root::Moves || Line.m_Root == EventMotion::Root::MovesFromFirst;
}

bool IsEventDue(float Start, float Now, float Before, bool IsFirst) noexcept
{
    static constexpr float kBeginning = 1.1920929e-07f; // 0x140AC7310

    return (IsFirst && Start <= kBeginning) || (Start > Before && Start <= Now);
}

void EventActors::Run(const EventBlock& Block, float Now, float Before, bool IsFirst)
{
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kLate = 0.1f; // 0x140D4F044, of a frame

    for (Role& Part : m_Roles[&Block])
    {
        Place(Part, IsFirst ? 0.0f : Now - Before);
    }

    // All that have been due so far, one after the other: the last one says how it is.
    const float Frame = std::max(Now * kFramesPerSecond - kLate, 0.0f);

    for (const EventShow& Line : Block.m_Shows)
    {
        if (CActorModelBase* const pActor = Line.m_Frame <= Frame ? Find(Block, Line.m_Model, Line.m_Number) : nullptr)
        {
            Line.m_Parts == EventShow::kWhole ? pActor->SetShown(Line.m_bIsOn)
                                              : pActor->ShowParts(static_cast<uint32_t>(Line.m_Parts), Line.m_bIsOn);
        }
    }

    for (const EventMotion& Line : Block.m_Motions)
    {
        Role* const pPart = IsEventDue(Line.m_Start, Now, Before, IsFirst) ? FindRole(Block, Line.m_Model, Line.m_Number) : nullptr;

        if (pPart != nullptr)
        {
            Play(*pPart, Line, static_cast<float>(Block.m_Camera.m_Length));
        }
    }
}
