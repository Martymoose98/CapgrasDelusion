#include "game/ActorPhysics.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "capgras/Log.h"
#include "game/PhysicsBoneManager.h"
#include "game/ResKpk.h"
#include "game/StageWind.h"
#include "libtp/mot/ResPBC.h"
#include "libtp/mot/ResPBS.h"

using snow::physics_bone_param_package;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::mot::Cjf;

static constexpr float kUnevenWind = 0.2f;  // 0x140ABEBE4
static constexpr float kStartOfWind = 0.5f; // 0x14110C7B8: what the start of a chain feels of the wind
static constexpr float kLargestStep = 2.0f; // 0x140D4F098: metres in a frame, above which chains are held
static constexpr float kStepsToRest[] = {
    0.512f, 0.256f, 0.128f, 0.064f, 0.032f, 0.032f, 0.032f, 0.016f, 0.016f, 0.016f, 0.016f, 0.016f
}; // 0x140AF3DB0

static void Collect(const tp::res::ResourcePack& Pack, PhysicsFiles& Found)
{
    for (const std::unique_ptr<tp::res::Resource>& File : Pack.GetResources())
    {
        if (const auto* const pBones = dynamic_cast<const tp::mot::ResPBS*>(File.get()))
        {
            Found.m_Bones = pBones->GetBones();
        }
        else if (const auto* const pShapes = dynamic_cast<const tp::mot::ResPBC*>(File.get()))
        {
            Found.m_pCollision = pShapes->GetData();
        }
        else if (const auto* const pModel = dynamic_cast<const ResMDVL*>(File.get()))
        {
            Found.m_OldModel = pModel->GetFile();
        }
    }

    for (const tp::res::ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        if (Needed.m_Pack)
        {
            Collect(*Needed.m_Pack, Found);
        }
    }
}

PhysicsFiles PhysicsFiles::Find(const tp::res::ResourcePack& Pack)
{
    PhysicsFiles Found;
    Collect(Pack, Found);

    return Found;
}

/** @brief The last part of a PACK's name in small letters: what the table calls a model. */
static std::string GetModelName(const tp::res::ResourcePack& Pack)
{
    std::string Name = Pack.GetName().GetText();
    Name = Name.substr(Name.rfind('/') + 1);
    std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Name;
}

void ActorPhysics::Clear(void) noexcept
{
    m_pManager = nullptr;
    m_pOldManager = nullptr;
    m_Binder.reset();
    m_Chains.clear();
    m_HasChainShape = {};
    m_Shares.clear();
    m_bIsEnabled = true;
    m_bResets = m_bComesToRest = m_bRests = m_bMovesAlong = false;
    m_HoldFrames = 0;
}

bool ActorPhysics::HasBones(void) const noexcept { return GetBones() != nullptr || !m_Chains.empty(); }

tp::mot::PhysicsBoneSet* ActorPhysics::GetBones(void) const noexcept
{
    if (m_Binder)
    {
        return &m_Binder->GetBones();
    }

    return m_pManager != nullptr && m_pManager->GetPhysicsBones().GetCount() > 0 ? &m_pManager->GetPhysicsBones() : nullptr;
}

void ActorPhysics::Create(const tp::res::ResourcePack& Pack, const ActorMotion& Motion)
{
    Create(PhysicsFiles::Find(Pack), Motion.GetManager(), Motion.GetOldManager(), GetModelName(Pack),
           snow::app_physics_bone_manager::GetInstance().GetValues());
}

void ActorPhysics::Create(const PhysicsFiles& Files, tp::mot::CMotionManagerBase* pManager, CModelMotionManager* pOldManager,
                          const std::string& Model, const physics_bone_param_package* pValues)
{
    Clear();

    const Cjf* const pSkeleton = pManager != nullptr      ? pManager->GetSkeleton()
                                 : pOldManager != nullptr ? pOldManager->GetSkeleton()
                                                          : nullptr;

    if (pSkeleton == nullptr)
    {
        return;
    }

    m_pManager = pManager;
    m_pOldManager = pManager == nullptr ? pOldManager : nullptr;

    if (m_pManager != nullptr)
    {
        m_pManager->SetPhysicsBones(Files.m_Bones, Files.m_pCollision);
        m_pManager->SetPhysicsEnabled(false); // its steps are done here

        // 0x140621510 (read).
        for (const tp::mot::PhysicsBone& Bone : m_pManager->GetPhysicsBones().GetBones())
        {
            m_Shares.push_back({ Bone.GetJoint() });
        }
    }
    else
    {
        m_Binder = !Files.m_Bones.empty() ? SnowBonePhysicsBinder::Create(*pSkeleton, Files.m_Bones, Files.m_pCollision) : nullptr;
    }

    // Retail makes the chains of a model with a binder, too, and never steps them.
    if (m_pOldManager != nullptr && !m_Binder)
    {
        CreateChains(Files.m_OldModel);
    }

    if (pValues == nullptr || !HasBones())
    {
        return;
    }

    if (GetBones() != nullptr)
    {
        const std::string Wanted = m_Binder ? snow::app_physics_bone_manager::GetNewName(Model) : Model;

        if (const physics_bone_param_package::BoneModel* const pEntry = pValues->FindBoneModel(Wanted.c_str()))
        {
            ApplyBoneValues(*pEntry, *pSkeleton);
        }
    }
    else if (const physics_bone_param_package::ChainModel* const pEntry = pValues->FindChainModel(Model.c_str()))
    {
        ApplyChainValues(*pEntry, *pSkeleton);
    }
}

void ActorPhysics::CreateChains(const tp::res::Kpk& Model)
{
    const PhysicalChainTables Tables = PhysicalChainTables::Read(Model);
    const Cjf& Skeleton = *m_pOldManager->GetSkeleton();

    for (const ChainRecord& Record : Tables.m_Chains)
    {
        Chain Made = { CPhysicalChainModelBase::Create(Record, *m_pOldManager), {} };
        std::copy(std::begin(Record.m_Shapes), std::end(Record.m_Shapes), Made.m_Shapes.begin());
        m_Chains.push_back(std::move(Made));
    }

    // 0x1401563DC: without the last one retail drops them all.
    if (!m_Chains.empty() && !m_Chains.back().m_Chain)
    {
        m_Chains.clear();
    }

    std::erase_if(m_Chains, [](const Chain& Next) { return !Next.m_Chain; });

    const size_t ShapeCount = std::min(Tables.m_Shapes.size(), m_ChainShapes.size());

    for (size_t Index = 0; Index < ShapeCount; ++Index)
    {
        const ChainShapeRecord& Record = Tables.m_Shapes[Index];
        const int32_t Joint = Skeleton.FindBone(Record.m_Joint);
        const int32_t OtherJoint = Skeleton.FindBone(Record.m_OtherJoint);

        // A deliberate difference: retail (0x140404DB0) hands out a shape without a joint with whatever was in its memory.
        m_HasChainShape[Index] = Joint >= 0;
        m_ChainShapes[Index] = { Record.m_Kind,
                                 Joint,
                                 OtherJoint >= 0 ? OtherJoint : Joint,
                                 { Record.m_Offset[0], Record.m_Offset[1], Record.m_Offset[2] },
                                 Record.m_Size };
    }
}

/** @brief The first half of 0x140158A10 (read): a value goes for a joint and all first children below it, so a later one may take the place
 * of an earlier one. */
void ActorPhysics::ApplyBoneValues(const physics_bone_param_package::BoneModel& Values, const Cjf& Skeleton) noexcept
{
    for (const physics_bone_param_package::WindJoint& Next : Values.m_Joints.Get())
    {
        for (int32_t Joint = Skeleton.FindBone(Next.m_Joint.m_Text.Get()); Joint >= 0; Joint = Skeleton.GetFirstChild(Joint))
        {
            GetBones()->SetWindResponse(Next.m_Response, Joint);
        }
    }

    if (Values.m_Motions.m_Count > 0)
    {
        capgras::NotBuilt(0x1406212D0, "how strongly bones swing while a motion plays");
    }
}

/** @brief The second half of it, and 0x14015D920 for the shapes (read). */
void ActorPhysics::ApplyChainValues(const physics_bone_param_package::ChainModel& Values, const Cjf& Skeleton)
{
    using Shape = physics_bone_param_package::Shape;

    const std::span<const Shape> Shapes = Values.m_Shapes.Get();
    const size_t ShapeCount = std::min(Shapes.size(), m_ChainShapes.size());

    for (size_t Index = 0; Index < ShapeCount; ++Index)
    {
        const Shape& Next = Shapes[Index];
        const int32_t Joint = Skeleton.FindBone(Next.m_Joint.Get());

        if (Joint < 0 || Next.m_Kind == Shape::Kind_None || Next.m_Kind > Shape::Kind_Box)
        {
            continue;
        }

        ChainShape Made = { ChainShapeRecord::Kind_Sphere,
                            Joint,
                            Skeleton.FindBone(Next.m_OtherJoint.Get()),
                            { Next.m_Offset[0], Next.m_Offset[1], Next.m_Offset[2] },
                            { Next.m_Radius, Next.m_Length, 0.0f } };

        if (Next.m_Kind == Shape::Kind_Capsule)
        {
            Made.m_Kind = ChainShapeRecord::Kind_Capsule;
        }
        else if (Next.m_Kind == Shape::Kind_Box)
        {
            Made.m_Kind = ChainShapeRecord::Kind_Box;
            Made.m_Size = { Next.m_HalfSize[0], Next.m_HalfSize[1], Next.m_HalfSize[2] };
        }

        m_ChainShapes[Index] = Made;
        m_HasChainShape[Index] = true;
    }

    for (const physics_bone_param_package::ChainJoint& Next : Values.m_Joints.Get())
    {
        const int32_t Joint = Skeleton.FindBone(Next.m_Joint.m_Text.Get());
        const auto Found =
            std::find_if(m_Chains.begin(), m_Chains.end(), [Joint](const Chain& Other) { return Other.m_Chain->GetFirstJoint() == Joint; });

        if (Joint < 0 || Found == m_Chains.end())
        {
            continue;
        }

        // Below 0 the model's own value stays. 0x140158A10
        CPhysicalChainModelBase& Changed = *Found->m_Chain;
        const auto Set = [&Changed](void (CPhysicalChainBase::*pSet)(float) noexcept, float Value)
        {
            if (Value >= 0.0f)
            {
                (Changed.*pSet)(Value);
            }
        };

        Set(&CPhysicalChainBase::SetPull, Next.m_Pull);
        Set(&CPhysicalChainBase::SetSpring, Next.m_Spring);
        Set(&CPhysicalChainBase::SetBounce, Next.m_Bounce);
        Set(&CPhysicalChainBase::SetWindResponse, Next.m_WindResponse);

        // And so does the number of a shape. 0x140153A50
        for (size_t Index = 0; Index < Found->m_Shapes.size(); ++Index)
        {
            Found->m_Shapes[Index] = Next.m_Shapes[Index] >= 0 ? Next.m_Shapes[Index] : Found->m_Shapes[Index];
        }
    }

    if (Values.m_Motions.m_Count > 0)
    {
        capgras::NotBuilt(0x1406212D0, "how strongly bones swing while a motion plays");
    }
}

void ActorPhysics::UpdateOld(float Seconds, const CMatrix& Place, const CVector& LastWay)
{
    if (m_pOldManager != nullptr)
    {
        if (sqrtf(LastWay.m_X * LastWay.m_X + LastWay.m_Y * LastWay.m_Y + LastWay.m_Z * LastWay.m_Z) > kLargestStep)
        {
            m_HoldFrames = std::max(m_HoldFrames, 1);
        }

        if (m_Binder)
        {
            UpdateBinder(Seconds, Place);
        }
        else
        {
            if (m_bResets)
            {
                for (const Chain& Next : m_Chains)
                {
                    if (m_bIsEnabled)
                    {
                        Next.m_Chain->Reset();
                    }
                }

                if (m_bComesToRest && m_bIsEnabled)
                {
                    ComeToRest(Place.GetColumn(tp::K_MATH::kTranslationColumn));
                }

                m_bResets = m_bComesToRest = false;
            }

            UpdateChains(Seconds, Place.GetColumn(tp::K_MATH::kTranslationColumn));
        }
    }

    // For the models that libtp moves, too.
    m_bMovesAlong = m_bMovesAlong && m_HoldFrames > 0;
    m_HoldFrames = std::max(m_HoldFrames - 1, 0);
}

/** @brief The end of 0x140157350, then the first half of 0x140153A50 (read). */
void ActorPhysics::UpdateBinder(float Seconds, const CMatrix& Place)
{
    tp::mot::PhysicsBoneSet& Bones = m_Binder->GetBones();

    if (!m_bIsEnabled)
    {
        return;
    }

    if (m_bMovesAlong)
    {
        Bones.MoveAlong();
    }

    const bool Resets = m_bResets;
    m_bResets = false;

    if (Resets)
    {
        Bones.FadeToMotion(0.0f);
        Bones.Reset(m_Binder->GetManager());
    }

    m_Binder->Update(Seconds, Place, *m_pOldManager);

    if (Resets)
    {
        Bones.Reset(m_Binder->GetManager());
        Bones.FadeToPhysics(0.0f, tp::mot::PhysicsBoneSet::kAllJoints);

        if (m_bComesToRest)
        {
            m_bComesToRest = false;

            for (const float Step : kStepsToRest)
            {
                m_Binder->Update(Step, Place, *m_pOldManager);
            }
        }
    }

    const CVector Wind = StageWind::GetInstance().GetWindAt(Place.GetColumn(tp::K_MATH::kTranslationColumn));
    Bones.AddWind(Wind * kStartOfWind, Wind, m_Binder->GetRandom(), kUnevenWind);
}

/** @brief The second half of 0x140153A50 (read). */
void ActorPhysics::UpdateChains(float Seconds, const CVector& Position)
{
    if (!m_bIsEnabled || m_Chains.empty())
    {
        return;
    }

    std::array<std::unique_ptr<CChainCollisionBase>, kMaxChainShapes> Shapes;

    for (size_t Index = 0; Index < Shapes.size(); ++Index)
    {
        if (m_HasChainShape[Index])
        {
            const ChainShape& From = m_ChainShapes[Index];
            Shapes[Index] =
                CChainCollisionBase::Create(From.m_Kind, From.m_Joint, From.m_OtherJoint, From.m_Offset, From.m_Size, *m_pOldManager);
        }
    }

    const CVector Wind = StageWind::GetInstance().GetWindAt(Position);

    for (const Chain& Next : m_Chains)
    {
        std::array<const CChainCollisionBase*, kShapesPerChain> InTheWay;
        size_t Count = 0;

        for (const int32_t Number : Next.m_Shapes)
        {
            if (Number >= 0 && Number < kMaxChainShapes && Shapes[static_cast<size_t>(Number)])
            {
                InTheWay[Count++] = Shapes[static_cast<size_t>(Number)].get();
            }
        }

        Next.m_Chain->SetCollisions({ InTheWay.data(), Count });
        Next.m_Chain->AddWind(Wind * kStartOfWind, Wind, kUnevenWind);

        if (m_HoldFrames <= 0)
        {
            Next.m_Chain->Update(Seconds);
            continue;
        }

        Next.m_Chain->FollowModel();

        if (!m_bMovesAlong)
        {
            Next.m_Chain->Reset();
        }
    }
}

/** @brief The older chains are stepped until they hang still, before anybody sees them. */
void ActorPhysics::ComeToRest(const CVector& Position)
{
    for (const float Step : kStepsToRest)
    {
        UpdateChains(Step, Position);
    }
}

ActorPhysics::JointShare* ActorPhysics::FindShare(int32_t Joint) noexcept
{
    const auto Found = std::find_if(m_Shares.begin(), m_Shares.end(), [Joint](const JointShare& Next) { return Next.m_Joint == Joint; });

    return Found != m_Shares.end() ? &*Found : nullptr;
}

void ActorPhysics::SetMotionShare(int32_t Joint, float Share, float Seconds) noexcept
{
    static constexpr float kCurve = 0.18f;
    static constexpr float kLastRate = 0.08f;

    if (JointShare* const pShare = FindShare(Joint))
    {
        LerpOption Option = LerpOption::InTime(Seconds, kCurve);
        Option.m_Rate = kLastRate;
        pShare->m_Value.Start(pShare->m_Value.Get(), Share, Option);
    }
}

void ActorPhysics::EndMotionShare(int32_t Joint) noexcept
{
    static constexpr float kRate = 0.1f;

    if (JointShare* const pShare = FindShare(Joint))
    {
        pShare->m_Value.Start(pShare->m_Value.Get(), 0.0f, LerpOption::ByRate(kRate));
    }
}

void ActorPhysics::UpdateShares(float Seconds) noexcept
{
    for (JointShare& Next : m_Shares)
    {
        Next.m_Value.Update(Seconds);
        m_pManager->GetPhysicsBones().SetMotionShare(std::clamp(Next.m_Value.Get(), 0.0f, 1.0f), Next.m_Joint);
    }
}

void ActorPhysics::UpdateNew(float Seconds, const CVector& Position)
{
    static tp::math::XorShift128 s_Random; // 0x142D167D0: one for all models that libtp moves

    tp::mot::PhysicsBoneSet* const pBones = m_pManager != nullptr ? GetBones() : nullptr;

    if (pBones == nullptr || !m_bIsEnabled)
    {
        return;
    }

    if (m_bMovesAlong)
    {
        pBones->MoveAlong();
    }

    bool Resets = m_bResets;
    m_bResets = false;

    const auto HangUp = [pBones, this](void)
    {
        pBones->Reset(*m_pManager);
        pBones->FadeToPhysics(0.0f, tp::mot::PhysicsBoneSet::kAllJoints);
    };

    if (Resets)
    {
        pBones->FadeToMotion(0.0f);
        pBones->Reset(*m_pManager);
    }

    m_pManager->UpdatePhysics(Seconds);

    if (m_bRests)
    {
        m_bRests = false;

        if (Resets)
        {
            HangUp();
            Resets = false;
        }

        m_pManager->ResetAndUpdatePhysics();
    }

    const CVector Wind = StageWind::GetInstance().GetWindAt(Position);
    pBones->AddWind(Wind * kStartOfWind, Wind, s_Random, kUnevenWind);

    if (!Resets)
    {
        return;
    }

    HangUp();

    if (m_bComesToRest)
    {
        m_bComesToRest = false;

        for (const float Step : kStepsToRest)
        {
            m_pManager->RestorePose();
            m_pManager->UpdatePhysics(Step);
        }
    }
}
