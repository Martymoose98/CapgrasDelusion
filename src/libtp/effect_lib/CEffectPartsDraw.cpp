#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

#include "capgras/Log.h"
#include "libtp/effect_lib/CEffect.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/effect_lib/CEffectPartsBase.h"
#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/eft/ResEfd.h"

/** @brief The part of CEffectPartsBase that sorts the particles and makes their corners. */
namespace tp::effect_lib
{

using eft::EmitterRecord;
using eft::ParticleRecord;

static constexpr float kOpaque = 255.0f;
static constexpr float kLeastOpacity = 10.0f * 0.0001f; // 0x1413A5210 times 0x140D4F01C, a little less than 0.001f
static constexpr float kNearlyOpaque = 0.95f;  // 0x140ACF140
static constexpr float kSecondsPerFrame = 1.0f / 60.0f;
static constexpr float kWholeNumber = 0.01f;   // in 0x1408D1910, on what should come out whole

static void Store(const Vector4& Source, float (&Target)[3]) noexcept
{
    Target[0] = Source.m_X;
    Target[1] = Source.m_Y;
    Target[2] = Source.m_Z;
}

/**
 * @brief A lit sprite is lit as if it were a cushion: its corners look away from its middle. 0x1407FF8C0 for the shaders 3, 4, 7 and 11,
 * and 0x1408001C0 for 14 to 19 (read), which alone take the tangents. @param Shown the sprite's own axes.
 */
static void BendNormals(const CMatrix& Shown, const ParticleRecord& Record,
                        EffectVertex (&Corners)[EffectDrawList::kCornerCount]) noexcept
{
    static constexpr float kSignX[EffectDrawList::kCornerCount] = { 1.0f, 1.0f, -1.0f, -1.0f };
    static constexpr float kSignY[EffectDrawList::kCornerCount] = { -1.0f, 1.0f, -1.0f, 1.0f };
    const float X = -std::sin(Record.m_NormalY) * std::cos(Record.m_NormalX);
    const float Y = std::sin(Record.m_NormalX);
    const float Z = std::cos(Record.m_NormalY) * std::cos(Record.m_NormalX);

    for (uint32_t Index = 0; Index < EffectDrawList::kCornerCount; ++Index)
    {
        const Vector4 Normal = TransformDirection(Shown, { kSignX[Index] * X, kSignY[Index] * Y, Z, 0.0f });
        Store(Normal, Corners[Index].m_Detail);

        if (IsSolidShader(Record.m_Shader))
        {
            Store(Cross({ Shown.m_Rows[0][1], Shown.m_Rows[1][1], Shown.m_Rows[2][1], 0.0f }, Normal), Corners[Index].m_Tangent);
        }
    }
}

/** @brief The sprite's own axes: the other way of 0x1407FF8C0 (read), for shader 1, whose normals are in a texture. */
static void SetPlainNormals(const CMatrix& Shown, EffectVertex (&Corners)[EffectDrawList::kCornerCount]) noexcept
{
    for (EffectVertex& Corner : Corners)
    {
        Store({ Shown.m_Rows[0][2], Shown.m_Rows[1][2], Shown.m_Rows[2][2], 0.0f }, Corner.m_Detail);
        Store({ Shown.m_Rows[0][0], Shown.m_Rows[1][0], Shown.m_Rows[2][0], 0.0f }, Corner.m_Tangent);
    }
}

/**
 * @brief The normal of a flat quad, and as its tangent the x axis, turned on the shortest way that brings z to the normal. In 0x1408085F0
 * (read), for a solid stripe.
 */
static void SetFlatNormals(EffectVertex (&Corners)[EffectDrawList::kCornerCount]) noexcept
{
    static constexpr float kStraight = 0.99999f; // 0x140AC7480
    const Vector4& LeftAbove = Corners[1].m_Position;
    Vector4 Normal = Cross(Corners[0].m_Position - LeftAbove, Corners[2].m_Position - LeftAbove);
    Normal = IsNotZero(Normal) ? Normalize(Normal) : Normal;

    Vector4 Tangent = { 1.0f, 0.0f, 0.0f, 0.0f };
    Vector4 Shown = { 0.0f, 0.0f, 1.0f, 0.0f };

    if (Normal.m_Z < -kStraight)
    {
        Tangent.m_X = -1.0f;
        Shown.m_Z = -1.0f;
    }
    else if (Normal.m_Z <= kStraight && IsNotZero(Normal))
    {
        const float Share = 1.0f / (1.0f + Normal.m_Z);
        Tangent = { 1.0f - Normal.m_X * Normal.m_X * Share, -Normal.m_X * Normal.m_Y * Share, -Normal.m_X, 0.0f };
        Shown = Normal;
    }

    for (EffectVertex& Corner : Corners)
    {
        Store(Shown, Corner.m_Detail);
        Store(Tangent, Corner.m_Tangent);
    }
}

/**
 * @brief Puts the least distance first, and equal ones in the order in which retail has them. 0x1407F3A20 (read): a comb sort whose gap
 * never is 9 or 10.
 */
static void SortWithComb(std::vector<const CParticleStatus*>& Particles)
{
    static constexpr float kFirstShrink = 1.3f;
    static constexpr float kShrink = 0.76923078f;

    const int32_t Count = static_cast<int32_t>(Particles.size());
    int32_t Gap = static_cast<int32_t>(static_cast<float>(Count) / kFirstShrink);
    bool bSwapped = true;

    while (Gap > 0 || bSwapped)
    {
        Gap = std::max(Gap, 1);
        Gap = Gap == 9 || Gap == 10 ? 11 : Gap;
        bSwapped = false;

        for (int32_t Index = 0; Index + Gap < Count; ++Index)
        {
            const CParticleStatus*& Left = Particles[static_cast<size_t>(Index)];
            const CParticleStatus*& Right = Particles[static_cast<size_t>(Index + Gap)];

            if (Left->m_Distances[0] > Right->m_Distances[0])
            {
                std::swap(Left, Right);
                bSwapped = true;
            }
        }

        Gap = static_cast<int32_t>(static_cast<float>(Gap) * kShrink);
    }
}

/** @brief Only the first Limit are put in order. 0x1407F2FB0 (read). */
static void SortFirst(std::vector<const CParticleStatus*>& Particles, size_t Limit)
{
    const auto IsBehind = [](const CParticleStatus* Left, const CParticleStatus* Right)
    { return Left->m_Distances[0] > Right->m_Distances[0]; };

    for (size_t Place = 0; Place + 1 < Limit; ++Place)
    {
        size_t Least = Place;

        for (size_t Index = Place + 1; Index < Limit; ++Index)
        {
            Least = IsBehind(Particles[Least], Particles[Index]) ? Index : Least;
        }

        std::swap(Particles[Place], Particles[Least]);
    }

    for (size_t Index = Limit; Index < Particles.size(); ++Index)
    {
        if (!IsBehind(Particles[Limit - 1], Particles[Index]))
        {
            continue;
        }

        std::swap(Particles[Limit - 1], Particles[Index]);

        for (size_t Place = Limit - 1; Place > 0 && IsBehind(Particles[Place - 1], Particles[Place]); --Place)
        {
            std::swap(Particles[Place - 1], Particles[Place]);
        }
    }
}

void CEffectPartsBase::Sort(void)
{
    std::vector<const CParticleStatus*> Particles;
    Particles.reserve(m_Count);
    ForEach([&Particles](const CParticleStatus& Particle) { Particles.push_back(&Particle); });

    if (Particles.size() < 2)
    {
        return;
    }

    if (m_Emitter.m_SortCount < static_cast<int32_t>(m_Count) / 2)
    {
        SortFirst(Particles, static_cast<size_t>(m_Emitter.m_SortCount));
    }
    else
    {
        SortWithComb(Particles);
    }

    const auto GetPlace = [this](const CParticleStatus* Particle) { return static_cast<int32_t>(Particle - m_Storage.data()); };
    m_Head = GetPlace(Particles.front());
    m_Tail = GetPlace(Particles.back());

    for (size_t Index = 0; Index < Particles.size(); ++Index)
    {
        CParticleStatus& Particle = m_Storage[static_cast<size_t>(GetPlace(Particles[Index]))];
        Particle.m_Previous = Index > 0 ? GetPlace(Particles[Index - 1]) : -1;
        Particle.m_Next = Index + 1 < Particles.size() ? GetPlace(Particles[Index + 1]) : -1;
    }
}

float CEffectPartsBase::FadeByDistance(float SquaredDistance, float NearFrom, float NearTo, float FarFrom, float FarTo) noexcept
{
    if (NearTo > 0.0f && NearTo * NearTo > SquaredDistance)
    {
        return std::max(0.0f, (std::sqrt(SquaredDistance) - NearFrom) / (NearTo - NearFrom));
    }

    if (FarFrom > 0.0f && SquaredDistance > FarFrom * FarFrom)
    {
        return 1.0f - std::min(1.0f, (std::sqrt(SquaredDistance) - FarFrom) / (FarTo - FarFrom));
    }

    return 1.0f;
}

float CEffectPartsBase::GetLightShareAt(const Vector4& Place) const noexcept
{
    if (m_Emitter.m_bLightFades == 0)
    {
        return 1.0f;
    }

    const Vector4 Way = Place - m_Manager.GetCameraPosition();

    return FadeByDistance(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z, m_Emitter.m_LightNearFadeFrom,
                          m_Emitter.m_LightNearFadeTo, m_Emitter.m_LightFarFadeFrom, m_Emitter.m_LightFarFadeTo);
}

uint8_t CEffectPartsBase::GetOpacityAt(float SquaredDistance) const noexcept
{
    static constexpr float kRounding = 255.5f; // in 0x14082EB60

    const float Opacity = FadeByDistance(SquaredDistance, m_Emitter.m_NearFadeFrom, m_Emitter.m_NearFadeTo, m_Emitter.m_FarFadeFrom,
                                         m_Emitter.m_FarFadeTo);

    return static_cast<uint8_t>(std::clamp(static_cast<int32_t>(Opacity * kRounding), 0, static_cast<int32_t>(kOpaque)));
}

void CEffectPartsBase::SortByDistance(void)
{
    if (m_Emitter.m_SortCount <= 0 && m_Emitter.m_bFadesByDistance == 0)
    {
        return;
    }

    // What is blended is drawn from far to near, what hides what is behind it from near to far.
    const float Sign = m_Particle.m_Blend == ParticleRecord::Blend_None ? 1.0f : -1.0f;

    for (int32_t Index = m_Head; Index >= 0; Index = m_Storage[static_cast<size_t>(Index)].m_Next)
    {
        CParticleStatus& Particle = m_Storage[static_cast<size_t>(Index)];
        const Vector4 Way = GetTranslation(GetParticleWorld(Particle)) - m_Manager.GetCameraPosition();
        const float SquaredDistance = Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z;
        Particle.m_Distances[0] = SquaredDistance * Sign;

        if (m_Emitter.m_bFadesByDistance != 0)
        {
            Particle.m_Opacities[0] = GetOpacityAt(SquaredDistance);
        }
    }

    if (m_Emitter.m_SortCount > 0)
    {
        Sort();
    }
}

CMatrix CEffectPartsBase::GetFacingWorld(void) const
{
    const CMatrix& Camera = m_Manager.GetCameraTransform();
    const bool bUpright = m_Emitter.m_EmitterFacing == 1;
    const Vector4 Place = GetTranslation(m_World);
    Vector4 Direction = Place - m_Manager.GetCameraPosition();
    Vector4 Up = { Camera.m_Rows[0][1], Camera.m_Rows[1][1], Camera.m_Rows[2][1], 0.0f };

    if (bUpright)
    {
        Direction.m_Y = 0.0f;
        Up.m_X = 0.0f;
        Up.m_Z = 0.0f;
    }

    CMatrix Result = IsNotZero(Direction) && IsNotZero(Up) ? LookAlong(Direction, Up) : m_Manager.GetBillboard(bUpright);
    SetTranslation(Result, Place);

    return Result;
}

bool CEffectPartsBase::HasTextureArea(void) const noexcept
{
    return m_Particle.m_StepTime > 0.0f || m_Particle.m_FlipU != 0 || m_Particle.m_FlipV != 0 || m_Particle.m_TextureU > 0.0f ||
           m_Particle.m_TextureV > 0.0f || m_Particle.m_TextureWidth > 0.0f || m_Particle.m_TextureHeight > 0.0f;
}

/** @brief Back into 0 to 1, where 1 itself stays. Inlined in 0x1408D1910 (read). */
static float WrapTexture(float Place) noexcept
{
    if (Place > 1.0f)
    {
        return Place - static_cast<float>(static_cast<int32_t>(Place));
    }

    return Place < 0.0f ? Place - static_cast<float>(static_cast<int32_t>(Place) - 1) : Place;
}

static int32_t GetWholeNumber(float Value) noexcept
{
    return static_cast<int32_t>(Value + kWholeNumber);
}

/**
 * @brief Retail also adds 1 / width and 2 / height of the texture, but divides whole numbers: that is 0 for every texture of more than two
 * rows, and left out here.
 */
CEffectPartsBase::TextureArea CEffectPartsBase::GetTextureArea(const CParticleStatus& Particle, int32_t Step) const noexcept
{
    const float Width = m_Particle.m_TextureWidth <= 0.0f ? 1.0f : m_Particle.m_TextureWidth;
    const float Height = m_Particle.m_TextureHeight <= 0.0f ? 1.0f : m_Particle.m_TextureHeight;
    const float StepU = m_Particle.m_StepU;
    const float Passed = static_cast<float>(Step) * StepU + m_Particle.m_TextureU;
    const bool bStepsOnlyAcross = std::fabs(m_Particle.m_StepV) <= std::numeric_limits<float>::epsilon();

    float U = WrapTexture(Passed);
    float V = WrapTexture(static_cast<float>(Step) * m_Particle.m_StepV + m_Particle.m_TextureV);

    // The pictures stand in rows: at the end of one it goes on with the next.
    const int32_t Rows = GetWholeNumber(1.0f / Height);

    if (bStepsOnlyAcross && Height < 1.0f && Rows >= 2)
    {
        const int32_t Row = static_cast<int32_t>(Passed) % Rows;
        V += static_cast<float>(Row < 0 ? Row + Rows : Row) * Height;
    }

    if (bStepsOnlyAcross && m_Particle.m_StepRounds > 0 && StepU > 0.0f)
    {
        const int32_t Columns = GetWholeNumber(1.0f / StepU);
        const int32_t First = GetWholeNumber(m_Particle.m_TextureU / StepU);

        if (Step >= Columns * Rows * m_Particle.m_StepRounds - First)
        {
            U = static_cast<float>(Columns - 1) * StepU;
            V = static_cast<float>(Rows - 1) * Height;
        }
    }

    TextureArea Area = { U, V, U + Width, V + Height };

    if ((Particle.m_Flags & CParticleStatus::Flag_FlippedU) != 0)
    {
        std::swap(Area.m_Left, Area.m_Right);
    }

    if ((Particle.m_Flags & CParticleStatus::Flag_FlippedV) != 0)
    {
        std::swap(Area.m_Top, Area.m_Bottom);
    }

    return Area;
}

CEffectPartsBase::TexturePlace CEffectPartsBase::GetTexturePlace(const CParticleStatus& Particle) const noexcept
{
    static constexpr TextureArea kWhole = { 0.01f, 0.01f, 0.99f, 0.99f }; // 0x14151EB70

    if (!HasTextureArea())
    {
        return { kWhole, kWhole, 0.0f };
    }

    const bool bBlends = BlendsPictures(m_Particle.m_Shader);
    int32_t Step = static_cast<int32_t>(Particle.m_Random % static_cast<uint32_t>(m_Particle.m_RandomSteps + 1));

    if (m_Particle.m_bNoSteps != 0 || m_Particle.m_StepTime <= 0.0f)
    {
        const TextureArea Area = GetTextureArea(Particle, Step);
        return { Area, Area, 0.0f };
    }

    const float Time = m_Particle.m_StepDelay > 0.0f ? Particle.m_Age - m_Particle.m_StepDelay : Particle.m_Age;
    const float Passed = Time / m_Particle.m_StepTime;
    float Share = 0.0f;

    if (Time >= 0.0f || m_Particle.m_StepDelay <= 0.0f)
    {
        static constexpr float kRounding = 0.5f;

        Step += static_cast<int32_t>(bBlends ? Passed : Passed + kRounding);
        Share = Passed - static_cast<float>(static_cast<int32_t>(Passed));
    }

    const TextureArea Area = GetTextureArea(Particle, Step);

    return bBlends ? TexturePlace{ Area, GetTextureArea(Particle, Step + 1), Share } : TexturePlace{ Area, Area, 0.0f };
}

Vector4 CEffectPartsBase::GetParticleColor(const CParticleStatus& Particle, const CurvePlace& Place) const noexcept
{
    Vector4 Color = ToVector(m_Particle.m_Color) * EvaluateOrOne(m_Particle.m_BrightnessCurve, Place);

    if (const eft::ColorRecord* const Colors = m_File.GetColors(m_Particle.m_Colors))
    {
        const CurvePlace Random = { static_cast<int32_t>(Particle.m_Random % eft::ColorRecord::kSampleCount), 0.0f };
        Color = Color * Evaluate(*Colors, m_Particle.m_bRandomColor != 0 ? Random : Place);
    }

    // The opacity goes its own way: the brightness does not count for it.
    float Opacity = m_Particle.m_Color.m_W * (static_cast<float>(Particle.m_Opacities[0]) / kOpaque);

    if (const eft::CurveRecord* const Curve = m_File.GetCurve(m_Particle.m_OpacityCurve))
    {
        Opacity *= Evaluate(*Curve, Place);
    }
    else
    {
        const float Left = Particle.m_Life - Particle.m_Age;

        if (m_Particle.m_FadeIn > Particle.m_Age)
        {
            Opacity *= std::min(1.0f, Particle.m_Age / m_Particle.m_FadeIn);
        }

        if (m_Particle.m_FadeOut > 0.0f && m_Particle.m_FadeOut > Left)
        {
            Opacity *= Left / m_Particle.m_FadeOut;
        }
    }

    if (const eft::CurveRecord* const Curve = m_File.GetCurve(m_Emitter.m_TakenOpacityCurve))
    {
        Opacity = std::max(0.0f, Opacity - Evaluate(*Curve, Place));
    }

    Color.m_W = Opacity;

    const bool bUnlit = !IsLitShader(m_Particle.m_Shader) && !IsSolidShader(m_Particle.m_Shader) &&
                        m_Particle.m_Shader != static_cast<uint32_t>(EffectShader::Distortion) &&
                        m_Particle.m_Kind != ParticleRecord::Kind_Model;
    const int32_t Brightness = m_Emitter.m_SceneBrightness;

    if (Brightness == EmitterRecord::SceneBrightness_Unlit ? bUnlit : Brightness != EmitterRecord::SceneBrightness_Never)
    {
        Color = m_Manager.GetSceneColor() * Color;
    }

    Color.m_W = std::max(Color.m_W, 0.0f);

    return Color;
}

float CEffectPartsBase::GetSpeedAngle(const CParticleStatus& Particle, const CurvePlace& Place) const noexcept
{
    Vector4 Speed = Particle.m_Speed;

    if ((Particle.m_Flags & CParticleStatus::Flag_KeepsSpeed) == 0)
    {
        Speed = ApplySpeedCurves(Speed, Place) + ToVector(m_Emitter.m_Acceleration) * Particle.m_Age;
    }

    if (m_Particle.m_bWorld == 0)
    {
        Speed = TransformDirection(m_World, Speed);
    }

    const Vector4 Seen = TransformDirection(m_Manager.GetView(), Speed);

    return -std::atan2(Seen.m_X, Seen.m_Y);
}

CMatrix CEffectPartsBase::TurnAboutAxis(const CMatrix& World) const
{
    static constexpr float kAlongTheView = 0.99999f; // 0x140801360: seen from its end, the axis says nothing
    static const CMatrix s_QuarterTurn = MakeTurnX(std::numbers::pi_v<float> / 2.0f);

    const CMatrix Seen = Multiply(m_Manager.GetView(), World);
    const float(&Eye)[4] = Seen.m_Rows[2]; // the way to the camera, as the sprite sees it
    CMatrix Result = World;

    if (std::fabs(Eye[2]) < kAlongTheView)
    {
        CMatrix Turn = MakeTurnZ(std::atan2(-Eye[0], Eye[1]));

        if (m_Emitter.m_Rotation.m_Z != 0.0f)
        {
            Turn = Multiply(Turn, MakeTurnY(m_Emitter.m_Rotation.m_Z));
        }

        Result = Multiply(Result, Turn);
    }

    return Multiply(Result, s_QuarterTurn);
}

CMatrix CEffectPartsBase::GetSpriteTransform(const CParticleStatus& Particle, bool bBillboard) const
{
    const CMatrix World = GetParticleWorld(Particle);

    if (m_Particle.m_Facing == ParticleRecord::Facing_SpaceAxis)
    {
        return TurnAboutAxis(World);
    }

    if (!bBillboard)
    {
        return World;
    }

    const CMatrix& Billboard = m_Manager.GetBillboard(m_Particle.m_Facing == ParticleRecord::Facing_CameraUpright);
    const float Angle = Particle.m_ScreenAngles[0];
    CMatrix Result = Billboard;

    if (m_Particle.m_Facing == ParticleRecord::Facing_SpaceCamera)
    {
        Result = Multiply(Billboard, World);
    }
    else if (Angle != 0.0f)
    {
        Result = Multiply(Billboard, MakeTurnZ(Angle));
    }

    SetTranslation(Result, GetTranslation(World));

    return Result;
}

float CEffectPartsBase::GetFacingOpacity(const CMatrix& Transform) const noexcept
{
    const eft::CurveRecord* const Curve = m_File.GetCurve(m_Emitter.m_FacingCurve);

    if (Curve == nullptr)
    {
        return 1.0f;
    }

    const Vector4 Normal = { Transform.m_Rows[0][2], Transform.m_Rows[1][2], Transform.m_Rows[2][2], 0.0f };
    const Vector4 Way = Normalize(GetTranslation(Transform) - m_Manager.GetCameraPosition());
    const float Cosine = Normal.m_X * Way.m_X + Normal.m_Y * Way.m_Y + Normal.m_Z * Way.m_Z;

    return Evaluate(*Curve, CurvePlace::Make(std::clamp(1.0f - std::fabs(Cosine), 0.0f, 1.0f) * CurvePlace::kLastSample));
}

void CEffectPartsBase::Draw(const Vector4& EffectColor, EffectDrawLists& Lists)
{
    if (m_bIsHidden)
    {
        return;
    }

    const Vector4 White = { 1.0f, 1.0f, 1.0f, EffectColor.m_W };
    const Vector4& Color = m_Particle.m_bIgnoresEffectColor != 0 ? White : EffectColor;

    if (m_Particle.m_Kind == ParticleRecord::Kind_Model)
    {
        DrawModels(Color, Lists);
        return;
    }

    if (m_Particle.m_Kind == ParticleRecord::Kind_TwoPointTrace || m_Particle.m_Kind == ParticleRecord::Kind_Cloth)
    {
        capgras::NotBuilt(0x1407F9A30, "tp::effect_lib: stripes between two points, and cloth, which no level uses");
        return;
    }

    const eft::EffectRecord& Effect = m_Effect.GetRecord();

    if (IsLitShader(m_Particle.m_Shader) && Effect.m_bAmbient != 0 && (Effect.m_AmbientColors >= 0 || Effect.m_bAmbientOwn != 0))
    {
        capgras::NotBuilt(0x1408CE30F, "tp::effect_lib: an effect's own light on its particles, which three effects have");
    }

    const CMatrix KeptWorld = m_World;

    if (m_Emitter.m_EmitterFacing >= 0)
    {
        m_World = GetFacingWorld();
    }

    DrawSprites(Color, Lists);
    m_World = KeptWorld;
}

/** @brief These face the camera. Retail compares once with and once without a sign, so what is below 0 does not. */
static bool IsBillboard(int32_t Facing) noexcept
{
    return Facing == ParticleRecord::Facing_SpaceCamera || (Facing >= 0 && Facing < ParticleRecord::Facing_SpaceAxis) ||
           Facing >= ParticleRecord::Facing_Count;
}

/** @brief Slot 13 of the meshes. 0x1408033A0 (read). */
void CEffectPartsBase::DrawModels(Vector4 EffectColor, EffectDrawLists& Lists)
{
    // If no particle has been moved in this frame, retail turns them to the camera by a frame without time. That bears those that are due,
    // and takes the emitter's own transform for the effect's, so that it counts twice.
    if (!m_bHasMoved && IsBillboard(m_Particle.m_Facing))
    {
        Update(0.0f, CMatrix(m_World), false);
    }

    m_bHasMoved = false;
    EffectColor.m_W *= GetEmitterOpacity();
    const Vector4 Scale = m_Effect.GetScale();
    const Vector4 Pivot = ToVector(m_Particle.m_Pivot);
    const int32_t* const Curves = m_Particle.m_SizeCurves;

    ForEach(
        [&](const CParticleStatus& Particle)
        {
            const CurvePlace Place = Particle.GetCurvePlace();

            // The curve of the opacity counts twice: here and in the particle's own colour.
            Vector4 Color = EffectColor;
            Color.m_W *= EvaluateOrOne(m_Particle.m_OpacityCurve, Place);

            if (m_Particle.m_LeastOpacity > Color.m_W)
            {
                return;
            }

            // Unlike those of the sprites, these curves count whatever the switch in front of them says (0x1408D1610, read).
            const bool bOneCurve = m_Particle.m_bOneSizeCurve != 0;
            const float CurveX = EvaluateOrOne(Curves[0], Place);
            const float CurveY = bOneCurve ? CurveX : EvaluateOrOne(Curves[1], Place);
            const float CurveZ = bOneCurve ? CurveX : EvaluateOrOne(Curves[2], Place);

            const Vector4 Size = { Scale.m_X * CurveX * Particle.m_Size[0], Scale.m_Y * CurveY * Particle.m_Size[1],
                                   Scale.m_Z * CurveZ * Particle.m_Size[2], 0.0f };
            CMatrix World = Multiply(Particle.m_Transform, MakeScale(Size));

            // It turns about the pivot instead of its own middle.
            if (IsNotZero(Pivot))
            {
                const Vector4 Moved = Pivot * Size;
                SetTranslation(World, GetTranslation(World) + Moved - TransformDirection(Particle.m_Transform, Moved));
            }

            if (m_Particle.m_bWorld == 0)
            {
                World = Multiply(m_World, World);
            }

            const int32_t Facing = m_Particle.m_Facing;
            const bool bSpace = Facing < 0 || (Facing >= ParticleRecord::Facing_SpaceAxis && Facing < ParticleRecord::Facing_Count);

            if (!bSpace || Facing == ParticleRecord::Facing_SpaceCamera)
            {
                const Vector4 Middle = GetTranslation(World);
                World = Multiply(m_Manager.GetBillboard(Facing == ParticleRecord::Facing_CameraUpright), MakeScale(Size));
                SetTranslation(World, Middle);
            }

            Color = Color * GetParticleColor(Particle, Place);
            Lists.m_Models.push_back({ &m_File, m_Particle.m_MeshName, &Particle, World, Color, Particle.m_Age });
        });
}

float CEffectPartsBase::GetEmitterOpacity(void) const noexcept
{
    const float OwnLength = std::fabs(m_Emitter.m_Length);
    const float Length = OwnLength > 0.0f ? OwnLength : std::fabs(m_Effect.GetRecord().m_Length);

    if (Length <= 0.0f)
    {
        return 1.0f;
    }

    return EvaluateOrOne(m_Emitter.m_OpacityCurve, CurvePlace::Make(std::min(1.0f, m_Time / Length) * CurvePlace::kLastSample));
}

void CEffectPartsBase::DrawSprites(Vector4 EffectColor, EffectDrawLists& Lists)
{
    EffectColor.m_W *= GetEmitterOpacity();

    EffectRunKind Kind;
    Kind.m_pFile = &m_File;
    Kind.m_Shader = m_Particle.m_Shader;
    Kind.m_Blend = m_Particle.m_Blend;
    Kind.m_DepthTest = m_Particle.m_DepthTest;
    Kind.m_bMirrorsTexture = m_Particle.m_bMirrorsTexture != 0;

    // What fades is no longer solid, but for the surfaces of the G-buffer, which get holes.
    if (Kind.m_Blend == ParticleRecord::Blend_None && !IsSolidShader(Kind.m_Shader) && EffectColor.m_W < kNearlyOpaque)
    {
        Kind.m_Blend = ParticleRecord::Blend_Alpha;
    }

    DrawParticles(EffectColor, Kind, Lists.Choose(Kind));
}

void CEffectPartsBase::DrawParticles(const Vector4& EffectColor, const EffectRunKind& Kind, EffectDrawList& List)
{
    for (int32_t Index = m_Head; Index >= 0; Index = m_Storage[static_cast<size_t>(Index)].m_Next)
    {
        DrawSprite(m_Storage[static_cast<size_t>(Index)], EffectColor, Kind, List);
    }
}

Vector4 CEffectPartsBase::GetSpriteScale(const CurvePlace& Place) const noexcept
{
    // The scale of the effect counts across and in depth, not in height (0x1408040E0, read); it has the same in all three.
    const Vector4& EffectScale = m_Effect.GetScale();
    Vector4 Scale = { EffectScale.m_X, EffectScale.m_Z, 0.0f, 0.0f };

    if (m_Particle.m_bSizeCurves != 0)
    {
        const float CurveX = EvaluateOrOne(m_Particle.m_SizeCurves[0], Place);
        Scale.m_X *= CurveX;
        Scale.m_Y *= m_Particle.m_bOneSizeCurve != 0 ? CurveX : EvaluateOrOne(m_Particle.m_SizeCurves[1], Place);
    }

    return Scale;
}

void CEffectPartsBase::AddQuad(const Quad& Source, const EffectRunKind& Kind, EffectDrawList& List) const
{
    const Vector4(&Places)[EffectDrawList::kCornerCount] = Source.m_Places;
    EffectVertex Corners[EffectDrawList::kCornerCount] = {};
    Vector4 Middle = (Places[0] + Places[1] + Places[2] + Places[3]) * (1.0f / static_cast<float>(EffectDrawList::kCornerCount));
    Middle.m_W = m_Particle.m_bMiddleNegative != 0 ? -1.0f : 1.0f;

    for (uint32_t Index = 0; Index < EffectDrawList::kCornerCount; ++Index)
    {
        const bool bAbove = (Index & 1) != 0;
        const bool bRight = (Index & 2) != 0;
        EffectVertex& Vertex = Corners[Index];
        Vertex.m_Position = Places[Index];
        Vertex.m_Color = bAbove ? Source.m_ColorAbove : Source.m_ColorBelow;
        Vertex.m_Texture[0] = bRight ? Source.m_Area.m_Right : Source.m_Area.m_Left;
        Vertex.m_Texture[1] = bAbove ? Source.m_Area.m_Top : Source.m_Area.m_Bottom;
        Vertex.m_Middle = Middle;
    }

    if (IsSolidShader(Kind.m_Shader))
    {
        SetFlatNormals(Corners);
        SetSurface(Corners);
    }

    List.Add(Kind, Corners);
}

std::array<int32_t, EffectRunKind::kMaxTextures> CEffectPartsBase::GetTextures(const CParticleStatus& Particle) const noexcept
{
    std::array<int32_t, EffectRunKind::kMaxTextures> Textures = { -1, -1, -1, -1 };

    for (uint32_t Index = 0; Index < GetTexturesPerSet(m_Particle.m_Shader); ++Index)
    {
        const size_t Number = static_cast<size_t>(Particle.m_FirstTexture) + Index;

        if (Particle.m_FirstTexture >= 0 && Number < std::size(m_Emitter.m_Textures))
        {
            Textures[Index] = m_Emitter.m_Textures[Number];
        }
    }

    return Textures;
}

void CEffectPartsBase::SetSurface(EffectVertex (&Corners)[EffectDrawList::kCornerCount]) const noexcept
{
    static constexpr float kSurfaces[] = { 1.0f, 11.0f };
    const auto Number = static_cast<size_t>(m_Emitter.m_Surface);
    const float Surface = Number < std::size(kSurfaces) ? kSurfaces[Number] : 0.0f;

    for (EffectVertex& Corner : Corners)
    {
        Corner.m_Middle = { Surface, 0.0f, 0.0f, 1.0f };
    }
}

float CEffectPartsBase::GetFlowPhase(const CParticleStatus& Particle) const noexcept
{
    float Length = m_Particle.m_CycleLength;

    if (Length <= 0.0f)
    {
        Length = Particle.m_Life == 0.0f ? 1.0f : std::fabs(Particle.m_Life);
    }
    else if (m_Particle.m_CycleSpread > 0)
    {
        const int32_t Frames = static_cast<int32_t>(Particle.m_Random) % (2 * m_Particle.m_CycleSpread) - m_Particle.m_CycleSpread;
        Length += static_cast<float>(Frames) * kSecondsPerFrame;
        Length = Length < 0.0f ? kSecondsPerFrame : Length;
    }

    const float Cycles = Particle.m_Age / Length;

    return Cycles - static_cast<float>(static_cast<int32_t>(Cycles));
}

void CEffectPartsBase::DrawSprite(CParticleStatus& Particle, const Vector4& EffectColor, EffectRunKind Kind, EffectDrawList& List)
{
    if (Particle.m_Size[0] <= 0.0f || Particle.m_Size[1] <= 0.0f)
    {
        return;
    }

    const CurvePlace Place = Particle.GetCurvePlace();
    Vector4 Color = GetParticleColor(Particle, Place) * EffectColor;

    if (Color.m_W <= kLeastOpacity)
    {
        return;
    }

    const int32_t Facing = m_Particle.m_Facing;
    const bool bBillboard = IsBillboard(Facing);

    if (Facing == ParticleRecord::Facing_CameraSpeed)
    {
        Particle.m_ScreenAngles[0] = GetSpeedAngle(Particle, Place);
    }

    const CMatrix Transform = GetSpriteTransform(Particle, bBillboard);
    Color.m_W *= bBillboard ? 1.0f : GetFacingOpacity(Transform);

    const Vector4 Scale = GetSpriteScale(Place);
    const float HalfWidth = Particle.m_Size[0];
    const float HalfHeight = Particle.m_Size[1];
    Vector4 Pivot = ToVector(m_Particle.m_Pivot);

    // The pivot is given for the size without its random part.
    if (m_Emitter.m_Width > 0.0f && m_Emitter.m_Height > 0.0f)
    {
        Pivot.m_X = Pivot.m_X / m_Emitter.m_Width * HalfWidth;
        Pivot.m_Y = Pivot.m_Y / m_Emitter.m_Height * HalfHeight;
    }

    const TexturePlace Texture = GetTexturePlace(Particle);
    const float SignX[EffectDrawList::kCornerCount] = { -1.0f, -1.0f, 1.0f, 1.0f };
    const float SignY[EffectDrawList::kCornerCount] = { -1.0f, 1.0f, -1.0f, 1.0f };
    EffectVertex Corners[EffectDrawList::kCornerCount] = {};
    Vector4 Sum;

    for (uint32_t Index = 0; Index < EffectDrawList::kCornerCount; ++Index)
    {
        const bool bLeft = SignX[Index] < 0.0f;
        const bool bTop = SignY[Index] > 0.0f;
        const Vector4 Corner = { (SignX[Index] * HalfWidth - Pivot.m_X) * Scale.m_X, (SignY[Index] * HalfHeight - Pivot.m_Y) * Scale.m_Y,
                                 -Pivot.m_Z, 0.0f };

        EffectVertex& Vertex = Corners[Index];
        Vertex.m_Position = TransformPoint(Transform, Corner);
        Vertex.m_Color = Color;
        Vertex.m_Texture[0] = bLeft ? Texture.m_Now.m_Left : Texture.m_Now.m_Right;
        Vertex.m_Texture[1] = bTop ? Texture.m_Now.m_Top : Texture.m_Now.m_Bottom;
        Vertex.m_Detail[0] = bLeft ? Texture.m_Next.m_Left : Texture.m_Next.m_Right;
        Vertex.m_Detail[1] = bTop ? Texture.m_Next.m_Top : Texture.m_Next.m_Bottom;
        Vertex.m_Detail[2] = Texture.m_NextShare;
        Sum = Sum + Vertex.m_Position;
    }

    for (EffectVertex& Vertex : Corners)
    {
        Vertex.m_Middle = Sum * (1.0f / static_cast<float>(EffectDrawList::kCornerCount));
        Vertex.m_Middle.m_W = m_Particle.m_bMiddleNegative != 0 ? -1.0f : 1.0f;
    }

    if (IsAnyOf(Kind.m_Shader, { EffectShader::SoftFlow, EffectShader::Flow }))
    {
        // 0x1407FFEE0 (read).
        const Vector4 Flow = { GetFlowPhase(Particle), m_Particle.m_CycleStrength, 0.0f, 0.0f };

        for (EffectVertex& Vertex : Corners)
        {
            Store(Flow, Vertex.m_Detail);
        }
    }

    if (Kind.m_Shader == static_cast<uint32_t>(EffectShader::BlendedLit))
    {
        // 0x1407FF3B0 (read): the normal takes the place of the next picture.
        for (EffectVertex& Vertex : Corners)
        {
            std::copy(std::begin(Vertex.m_Detail), std::end(Vertex.m_Detail), Vertex.m_Tangent);
        }
    }

    if (IsLitShader(Kind.m_Shader) || IsSolidShader(Kind.m_Shader))
    {
        // Of all that face the camera, only this one is shaded with its own rotation (0x140804255, read).
        const CMatrix Shown = Facing == ParticleRecord::Facing_CameraLit ? GetParticleWorld(Particle) : Transform;

        if (Kind.m_Shader == static_cast<uint32_t>(EffectShader::MappedLit))
        {
            SetPlainNormals(Shown, Corners);
        }
        else
        {
            BendNormals(Shown, m_Particle, Corners);
        }
    }

    if (IsSolidShader(Kind.m_Shader))
    {
        SetSurface(Corners);
    }

    Kind.m_Textures = GetTextures(Particle);
    List.Add(Kind, Corners);
}

} // namespace tp::effect_lib
