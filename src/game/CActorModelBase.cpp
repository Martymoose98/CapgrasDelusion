#include "game/CActorModelBase.h"

#include <iterator>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "capgras/Log.h"
#include "game/BgManager.h"
#include "game/CCamera.h"
#include "game/CEventMan.h"
#include "game/CSnowCamera.h"
#include "game/CameraDither.h"
#include "game/CollisionWorld.h"
#include "game/PartPlace.h"
#include "game/PlaceMath.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::res::ResourcePack;

CActorModelBase::~CActorModelBase(void) { RemoveCollision(); }

bool CActorModelBase::SetModel(tp::fnd::SharedHandle<ResourcePack> Pack)
{
    static constexpr CMatrix kHere;

    RemoveCollision();
    m_Mesh.reset();
    m_ShownParts.clear();
    m_RimFlashes.Clear();
    m_Physics.Clear();
    m_Parts = {};
    m_Pack = {};
    m_bHasLookedForShapes = false;
    m_pNearShapes = nullptr;

    if (!Pack || !Pack->IsReady())
    {
        return false;
    }

    const bool HasSkeleton = m_Motion.Create(*Pack, m_ChannelCount, kPlayersPerChannel);

    // 0x140156F00 (read) looks for these three and some more.
    m_Head = FindBone("HEAD");
    m_LeftEye = FindBone("LeftEye");
    m_RightEye = FindBone("RightEye");

    const ResourcePack* const pMeshPack = tp::gx::FindMeshPack(*Pack);
    tp::gx::GxRenderSystem& Graphics = tp::gx::GxRenderSystem::GetInstance();

    if (pMeshPack != nullptr && Graphics.HasDevice())
    {
        m_Mesh = std::make_unique<tp::gx::SceneMesh>();
        tp::gx::MeshSwitches Switches;
        Switches.m_bDithers = true; // 238: 0x1400EA810 for every actor with a model (measured)
        Switches.m_bDissolves = CanDissolve();
        Switches.m_bHasRimLight = HasRimLight();
        Switches.m_bHasOwnWorlds = HasTurningEyes();

        // Without a skeleton there are no bones to bring it to its place, as with Kaine's weapon: Draw does.
        const auto MeshKind = HasSkeleton ? tp::gx::SceneMesh::Kind::Moving : tp::gx::SceneMesh::Kind::Placed;

        if (!m_Mesh->Initialize(Graphics.GetDevice(), *pMeshPack, { &kHere, 1 }, MeshKind, nullptr, Switches))
        {
            m_Mesh.reset();
        }
    }

    if (pMeshPack == nullptr && !HasSkeleton)
    {
        return false;
    }

    if (m_Mesh && HasSkeleton && !m_Motion.GetBinder()->Bind(m_Mesh->GetHead()))
    {
        capgras::Log("%s: some bones of the mesh are not in the skeleton", Pack->GetName().GetText());
    }

    m_Pack = std::move(Pack);
    m_Parts = ModelParts(FindModelParts(*m_Pack));
    m_bThrowsLampShadow = ThrowsLampShadowAtFirst();
    ApplyShownParts();
    PlaceCollision();

    // What swings is hung up in the pose at rest.
    m_Motion.Update(0.0f, GetScaledPlace());
    m_Physics.Create(*m_Pack, m_Motion);
    PrepareExecute(0.0f);

    return true;
}

std::string CActorModelBase::GetModelName(void) const
{
    const std::string Path = m_Pack ? m_Pack->GetName().GetText() : "";
    std::string Name = Path.substr(Path.find_last_of('/') + 1);

    for (char& Letter : Name)
    {
        Letter = static_cast<char>(tolower(static_cast<unsigned char>(Letter)));
    }

    return Name;
}

void CActorModelBase::ShowParts(uint32_t Group, bool Shows)
{
    const auto [Switched, IsNew] = m_ShownParts.insert({ Group, Shows });

    if (!IsNew && std::exchange(Switched->second, Shows) == Shows)
    {
        return;
    }

    ApplyShownParts();
}

int32_t CActorModelBase::HandleScriptMessage(int32_t Number, int32_t Value)
{
    static constexpr int32_t kShowsParts = 204;
    static constexpr int32_t kHidesParts = 205;

    if (Number != kShowsParts && Number != kHidesParts)
    {
        return CActor::HandleScriptMessage(Number, Value);
    }

    ShowParts(static_cast<uint32_t>(Value), Number == kShowsParts);

    return 0;
}

void CActorModelBase::SetShownParts(const std::map<uint32_t, bool>& Parts)
{
    if (m_ShownParts != Parts)
    {
        m_ShownParts = Parts;
        ApplyShownParts();
    }
}

void CActorModelBase::SetThrowsLampShadow(bool Value)
{
    if (std::exchange(m_bThrowsLampShadow, Value) != Value)
    {
        ApplyShownParts();
    }
}

void CActorModelBase::ApplyShownParts(void)
{
    if (m_Mesh)
    {
        m_Mesh->SetPartVisibility(
            [this](const char* PartName)
            {
                PartVisibility Part;

                for (const auto& [Other, IsShown] : m_ShownParts)
                {
                    ApplyPartGroup(PartName, Other, IsShown, Part);
                }

                Part.m_bCastsLampShadow = Part.m_bCastsLampShadow && m_bThrowsLampShadow;

                return Part;
            });
    }
}

bool CActorModelBase::Play(int32_t Channel, const tp::mot::MotionOrder& Order) { return m_Motion.Play(Channel, Order); }

int32_t CActorModelBase::FindBone(const char* Name) const noexcept
{
    return m_Motion.GetSkeleton() != nullptr ? m_Motion.GetSkeleton()->FindBone(Name) : tp::mot::Cjf::kNoBone;
}

tp::K_MATH::CVector CActorModelBase::GetLookPlace(void) const noexcept
{
    return m_Head >= 0 ? GetBonePlace(m_Head).GetColumn(tp::K_MATH::kTranslationColumn) : CActor::GetLookPlace();
}

CVector CActorModelBase::GetAimMarkPlace(int32_t Point) const noexcept
{
    const int32_t Spine = GetAimPointCount() == 1 ? FindBone("Spine") : -1;

    return Spine >= 0 ? GetBonePlace(Spine).GetColumn(tp::K_MATH::kTranslationColumn) : GetAimPoint(Point);
}

CMatrix CActorModelBase::GetHeadPlace(void) const noexcept
{
    static constexpr float kQuarterTurn = 0.5f * std::numbers::pi_v<float>;

    // A bone of the neck points along its own x axis.
    return m_Head >= 0 ? GetBonePlace(m_Head) * snow::MakeTurnXyz({ -kQuarterTurn, -kQuarterTurn, 0.0f }) : GetMatrix();
}

CMatrix CActorModelBase::GetEyePlace(bool IsRight) const noexcept
{
    static constexpr float kHalfTurn = std::numbers::pi_v<float>;

    const int32_t Eye = IsRight && m_RightEye >= 0 ? m_RightEye : m_LeftEye;

    // How the bone of an eye lies: 0x140151410 (read).
    return Eye >= 0 ? GetBonePlace(Eye) * snow::MakeTurnXyz({ 0.0f, -0.5f * kHalfTurn, kHalfTurn }) : GetHeadPlace();
}

CMatrix CActorModelBase::GetBonePlace(int32_t Bone) const noexcept
{
    const tp::mot::Cjf* const pSkeleton = m_Motion.GetSkeleton();

    return pSkeleton != nullptr && Bone >= 0 && Bone < pSkeleton->GetBoneCount() ? m_Motion.GetBoneMatrix(Bone) : GetMatrix();
}

CMatrix CActorModelBase::GetPartPlace(int32_t Number) const noexcept
{
    // Three places that every model has: 0x140154630 (read).
    static constexpr int32_t kAtWaist = -2;
    static constexpr int32_t kOverFeet = -3;
    static constexpr CVector kOver = { 0.0f, 2.0f, 0.0f };

    if (Number == kAtWaist)
    {
        return GetWaistMatrix();
    }

    if (Number == kOverFeet)
    {
        CMatrix Place = GetMatrix();
        Place.SetColumn(tp::K_MATH::kTranslationColumn, GetPosition() + kOver);

        return Place;
    }

    const int32_t Part = m_Parts.Find(Number);

    return Part != ModelParts::kNone ? m_Parts.GetPlace(Part, m_Motion) : GetMatrix();
}

void CActorModelBase::TurnHead(float Yaw, float Pitch) noexcept
{
    if (CMatrix* const pHead = CEventMan::GetInstance().IsRunning() ? nullptr : m_Motion.ChangeLocalMatrix(m_Head))
    {
        *pHead = *pHead * tp::K_MATH::MakeRotationZ(Pitch) * tp::K_MATH::MakeRotationX(Yaw);
    }
}

/** @brief The first three places once more, in a group of their own: what asks for moving things only finds them there. */
void CActorModelBase::PlaceCollision(void)
{
    static constexpr int32_t kAgainAsMoving = 3;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const tp::res::Kpk Files = FindCollision(*m_Pack);
    PlacedCollision& Moving = m_PlacedCollision[static_cast<size_t>(CollisionGroup::Moving)];

    for (int32_t Place = 0; Place < CollisionWorld::kPlaces; ++Place)
    {
        m_CollisionMeshes[Place] = World.Load(Files.GetBytes(Place));
        World.PlaceMovable(m_CollisionMeshes[Place], static_cast<CollisionGroup>(Place), GetOwner(), m_PlacedCollision[Place]);
    }

    for (int32_t Place = 0; Place < kAgainAsMoving; ++Place)
    {
        World.PlaceMovable(m_CollisionMeshes[Place], CollisionGroup::Moving, GetOwner(), Moving);
    }
}

void CActorModelBase::RemoveCollision(void) noexcept
{
    CollisionWorld& World = CollisionWorld::GetInstance();

    for (PlacedCollision& Placed : m_PlacedCollision)
    {
        World.Remove(Placed);
    }

    for (CollisionMeshes& Meshes : m_CollisionMeshes)
    {
        World.Unload(Meshes);
    }
}

/**
 * @brief With two bones and more the collision hangs on them, and their matrices bring it to its place. In 0x14015A4A0 and 0x140159060 (read).
 *
 * The files of the collision count the bones without the first, the root of all: both functions hand on the matrices from the second on.
 */
void CActorModelBase::MoveCollision(const CMatrix& Place)
{
    static constexpr size_t kBonesThatMove = 2;
    static constexpr size_t kRootBones = 1;

    std::vector<CMatrix> Bones;

    for (const PlacedCollision& Placed : m_PlacedCollision)
    {
        if (Placed.m_Entries.empty())
        {
            continue;
        }

        if (Bones.empty())
        {
            Bones = m_Motion.GetSkinMatrices();
        }

        CollisionWorld& World = CollisionWorld::GetInstance();

        if (Bones.size() < kBonesThatMove)
        {
            World.Move(Placed, Place);
            continue;
        }

        World.Move(Placed, CMatrix());
        World.MoveWithBones(Placed, Bones.data() + kRootBones);
    }
}

CMatrix CActorModelBase::GetScaledPlace(void) const noexcept
{
    CMatrix Place = tp::K_MATH::ScaleAxes(GetModelPlace(), m_ModelScale);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Place.GetColumn(tp::K_MATH::kTranslationColumn) + m_ModelOffset);

    return Place;
}

void CActorModelBase::PrepareExecute(float Seconds)
{
    m_Motion.Update(Seconds, GetScaledPlace());

    if (!m_Motion.IsNew() && !IsMovedByScene())
    {
        AdjustPose(Seconds);
    }

    m_Physics.UpdateOld(Seconds, GetMatrix(), GetLastWay());
}

void CActorModelBase::UpdateModel(float Seconds)
{
    CActor::UpdateModel(Seconds);

    // The motion has gone on in PrepareExecute; since then the actor has moved.
    const CMatrix Place = GetScaledPlace();
    m_Motion.MoveTo(Place);
    m_Physics.UpdateNew(Seconds, GetPosition());

    if (m_Motion.IsNew() && !IsMovedByScene())
    {
        AdjustPose(Seconds);
    }

    m_Physics.UpdateShares(Seconds);
    m_RimFlashes.Update(Seconds);
    MoveCollision(Place);
}

float CActorModelBase::GetShareSeen(float Distance, bool IsPlayer) noexcept
{
    const GameCameraParam::NearFade* const pFade = CSnowCamera::GetInstance().GetNearFade(IsPlayer);

    if (pFade == nullptr || Distance > pFade->m_Whole || CEventMan::GetInstance().IsRunning())
    {
        return 1.0f;
    }

    const float Range = pFade->m_Whole - pFade->m_Gone;

    return Distance < pFade->m_Gone || Range == 0.0f ? 0.0f : (Distance - pFade->m_Gone) / Range;
}

bool CActorModelBase::HasCameraInShapes(const snow::CameraDitherModel& Model, float More) const noexcept
{
    static constexpr float kAxes = 3.0f;
    static constexpr float kMiddle = 0.5f;

    const CVector Camera = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn);
    const float Scale = (m_ModelScale.m_X + m_ModelScale.m_Y + m_ModelScale.m_Z) / kAxes;

    for (const snow::CameraDitherShape& Shape : std::span(Model.m_Shapes.Get(), static_cast<size_t>(Model.m_ShapeCount)))
    {
        const char* const pBone = Shape.m_Bone.Get();
        const bool HasBone = pBone != nullptr && *pBone != '\0';
        CMatrix Place = HasBone ? GetBonePlace(FindBone(pBone)) : Shape.m_Part >= 0 ? GetPartPlace(Shape.m_Part) : GetMatrix();

        if (!HasBone && Shape.m_Part >= 0 && Shape.m_OtherPart >= 0 && Shape.m_OtherPart != Shape.m_Part)
        {
            const CVector First = Place.GetColumn(tp::K_MATH::kTranslationColumn);
            const CVector Way = GetPartPlace(Shape.m_OtherPart).GetColumn(tp::K_MATH::kTranslationColumn) - First;
            Place = LookAlong(tp::K_MATH::GetDirection(Way), { 0.0f, 1.0f, 0.0f }, First + Way * kMiddle);
        }

        const CVector Center =
            tp::K_MATH::Transform(Place, CVector{ Shape.m_Offset[0], Shape.m_Offset[1], Shape.m_Offset[2] } * Scale);

        if (tp::K_MATH::GetLength(Center - Camera) <= Shape.m_Radius * Scale + More)
        {
            return true;
        }
    }

    return false;
}

bool CActorModelBase::FadeByShapes(float Seconds)
{
    static constexpr float kCurve = 0.18f;

    const snow::CameraDitherPackage* const pAll = snow::CameraDitherFile::GetInstance().Get();

    if (!m_bHasLookedForShapes && pAll != nullptr)
    {
        m_bHasLookedForShapes = true;
        m_pNearShapes = snow::CameraDitherFile::GetInstance().Find(GetModelName());
        m_NearShare.Set(1.0f);
    }

    if (m_pNearShapes == nullptr)
    {
        return false;
    }

    if (CEventMan::GetInstance().IsRunning())
    {
        m_NearShare.Set(1.0f);

        return true;
    }

    // Retail asks whether the camera is the one that follows the player; any other one sees all of it.
    const bool IsIn = CameraManager::GetInstance().IsActive(CSnowCamera::GetInstance()) && HasCameraInShapes(*m_pNearShapes, pAll->m_More);
    const float Wanted = IsIn ? m_pNearShapes->m_Share : 1.0f;

    if (Wanted != m_NearShare.GetTarget())
    {
        m_NearShare.Start(m_NearShare.Get(), Wanted, LerpOption::InTime(IsIn ? pAll->m_InSeconds : pAll->m_OutSeconds, kCurve));
    }

    m_NearShare.Update(Seconds);
    AddDither(m_NearShare.Get());

    return true;
}

void CActorModelBase::FadeNearCamera(float Seconds)
{
    static constexpr uint32_t kFading = Kind_Companion | Kind_Enemy | Kind_Unknown10 | Kind_Person | Kind_Unknown800;

    if (!FadeByShapes(Seconds) && (GetKind() & kFading) != 0)
    {
        const CVector Camera = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn);
        AddDither(GetShareSeen(tp::K_MATH::GetLength(GetWaist() - Camera), false));
    }
}

void CActorModelBase::LastUpdate(float Seconds)
{
    CActor::LastUpdate(Seconds);
    FadeNearCamera(Seconds);
    m_ScriptDither.Update(Seconds);
    AddDither(m_ScriptDither.Get());
    m_Dither = std::exchange(m_NextDither, 1.0f);
}

void CActorModelBase::AppearByScript(void) noexcept
{
    static constexpr float kSeconds = 0.4f;
    static constexpr float kEven = 0.0f; // that it goes evenly is inferred: retail counts the time down

    m_ScriptDither.Set(0.0f);
    m_ScriptDither.Start(0.0f, 1.0f, LerpOption::InTime(kSeconds, kEven));
}

/** @brief In 0x140156C60 (read). Nothing takes who acts in a scene through their last update, so they are there as a whole (ours). */
void CActorModelBase::ApplyFading(void) noexcept
{
    const float Dither = IsMovedByScene() ? 1.0f : m_Dither;
    m_Mesh->SetMaterialValue("gAppDitherAlpha", { &Dither, 1 });

    if (CanDissolve())
    {
        const float Alpha = m_Opacity < 1.0f ? m_Opacity : m_ColorAlpha;
        m_Mesh->SetMaterialValue("gAppAlpha", { &Alpha, 1 });
        ApplyDissolveBall();
    }
}

/** @brief 0x140049760 (read). */
void CActorModelBase::ApplyDissolveBall(void) noexcept
{
    if (!m_DissolveBall)
    {
        return;
    }

    const DissolveLook& Look = m_DissolveBall->m_Look;

    const auto SetNumber = [this](const char* Name, float Value)
    {
        if (Value >= 0.0f)
        {
            m_Mesh->SetMaterialValue(Name, { &Value, 1 });
        }
    };

    const auto SetColor = [this](const char* Name, const float (&Color)[4])
    {
        if (Color[0] > 0.0f || Color[1] > 0.0f || Color[2] > 0.0f)
        {
            m_Mesh->SetMaterialValue(Name, Color);
        }
    };

    m_Mesh->SetMaterialValue("gAppDissolveSphereCenter", m_DissolveBall->m_Center);
    m_Mesh->SetMaterialValue("gAppDissolveSphereRadius", { &m_DissolveBall->m_Radius, 1 });
    SetNumber("gDissolveAlphaThreshold0", Look.m_Thresholds[0]);
    SetNumber("gDissolveAlphaThreshold1", Look.m_Thresholds[1]);
    SetNumber("gDissolveTransitionAlphaRate", Look.m_TransitionRate);
    SetColor("gDissolveTransitionEmissive0", Look.m_FirstColor);
    SetNumber("gDissolveTransitionEmissiveIntensity0", Look.m_FirstIntensity);
    SetColor("gDissolveTransitionEmissive1", Look.m_SecondColor);
    SetNumber("gDissolveTransitionEmissiveIntensity1", Look.m_SecondIntensity);
    SetNumber("gDissolveSphereFadeOffsetDistance", Look.m_FadeDistance);
}

bool CActorModelBase::PlayRimFlash(const char* Name, int32_t Id)
{
    const snow::ModelRimFlashParam* const pFlash = snow::ModelRimFlashFile::GetInstance().Find(Name);

    if (pFlash != nullptr)
    {
        m_RimFlashes.Play(*pFlash, Id);
    }

    return pFlash != nullptr;
}

/** @brief In 0x14015A4A0 and 0x140156C60 (read). */
void CActorModelBase::ApplyRimLight(void) noexcept
{
    const snow::ModelRimFlashes::Light Light = m_RimFlashes.Get().value_or(snow::ModelRimFlashes::Light());
    m_Mesh->SetMaterialValue("gAppRimColor", std::array{ Light.m_Color.m_X, Light.m_Color.m_Y, Light.m_Color.m_Z, Light.m_Narrowness });
}

void CActorModelBase::TurnEyes(void) noexcept
{
    static constexpr const char* kRows[][3] = { { "gAppWorldRow0", "gAppWorldRow1", "gAppWorldRow2" },
                                                { "gApp1WorldRow0", "gApp1WorldRow1", "gApp1WorldRow2" } };

    for (const bool IsRight : { false, true })
    {
        const CMatrix Place = GetEyePlace(IsRight);

        for (size_t Row = 0; Row < std::size(kRows[IsRight]); ++Row)
        {
            m_Mesh->SetMaterialValue(kRows[IsRight][Row], Place.m_Rows[Row]);
        }
    }
}

void CActorModelBase::Draw(void)
{
    if (m_Mesh && !m_Motion.IsCreated() && m_bIsModelShown)
    {
        ApplyFading();
        m_Mesh->SetWorld(GetScaledPlace());
    }
    else if (m_Mesh && m_bIsModelShown)
    {
        if (HasTurningEyes())
        {
            TurnEyes();
        }

        ApplyFading();

        if (HasRimLight())
        {
            ApplyRimLight();
        }

        m_Mesh->UpdateBones(*m_Motion.GetBinder());
    }
}

void CActorModelBase::SetCollisionEnabled(bool IsEnabled) noexcept
{
    for (const PlacedCollision& Placed : m_PlacedCollision)
    {
        CollisionWorld::GetInstance().SetEnabled(Placed, IsEnabled);
    }
}

void CActorModelBase::SetHasCollision(bool Value) noexcept
{
    m_bHasCollision = Value;
    SetCollisionEnabled(Value);
}

bool CActorModelBase::CollideWithLevel(float Seconds, uint32_t Frame)
{
    SetCollisionEnabled(false);
    const bool HasGone = CActor::CollideWithLevel(Seconds, Frame);
    SetCollisionEnabled(m_bHasCollision);

    return HasGone;
}

bool CActorModelBase::PutOnFloor(float Depth, bool Always, float Above)
{
    SetCollisionEnabled(false);
    const bool HasFloor = CActor::PutOnFloor(Depth, Always, Above);
    SetCollisionEnabled(m_bHasCollision);

    return HasFloor;
}

void CActorModelBase::PlaceAt(const CMatrix& Matrix, bool OnFloor)
{
    static constexpr float kFar = 2.0f;   // 0x140D4F098
    static constexpr float kNear = 0.01f; // 0x140D4F030

    const float Way = tp::K_MATH::GetLength(Matrix.GetColumn(tp::K_MATH::kTranslationColumn) - GetPosition());

    if (Way > kFar)
    {
        m_Physics.RequestReset(false);
    }

    CActor::PlaceAt(Matrix, OnFloor);

    if (Way > kNear && !m_Motion.IsNew())
    {
        PrepareExecute(0.0f);
        return;
    }

    m_Motion.MoveTo(GetScaledPlace());
}
