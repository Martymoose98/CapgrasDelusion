#include "game/EventLights.h"

#include <algorithm>
#include <iterator>
#include <numbers>
#include <utility>

#include "game/EventSceneText.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::effect_lib::CEmtLightPlayer;

static constexpr float kSecondsPerFrame = 1.0f / 60.0f;
static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
static constexpr float kLeastSoftness = 0.000017453292f; // between the two angles of a cone: a thousandth of a degree, 0x140397930
static constexpr uint8_t kSceneGroup = 5; // of CLightMan's, for all lights of scenes

void EventLights::Add(const EventCutLight& Light, int32_t Cut, const EventCurves& Curves)
{
    Entry& New = m_Lights.emplace_back(Entry{ .m_pLight = &Light, .m_Cut = Cut });
    New.m_pIntensity = Light.m_bHasIntensityCurve != 0 ? Curves.FindLight(Light.m_IntensityCurve.Get()) : nullptr;
    New.m_pPlace = Light.m_bHasPlaceCurve != 0 ? Curves.FindPlace(Light.m_PlaceCurve.Get()) : nullptr;
}

void EventLights::Load(const std::string& Folder)
{
    for (const Entry& Listed : m_Lights)
    {
        if (Listed.m_pLight->m_Kind == EventCutLight::Kind::SpotPath && Listed.m_pLight->m_PathFile.Get() != nullptr)
        {
            m_Paths.Load(Folder, Listed.m_pLight->m_PathFile.Get());
        }
    }
}

void EventLights::Clear(void)
{
    m_Lights.clear();
    m_Paths.Clear();
    CLightMan::GetInstance().SetSceneLights({}, {});
}

float GetEventLightFade(float Seconds, float FadeStart, float FadeEnd) noexcept
{
    if (FadeStart < 0.0f || FadeEnd <= 0.0f)
    {
        return 1.0f;
    }

    if (FadeEnd < FadeStart)
    {
        return std::clamp((Seconds - FadeEnd) / (FadeStart - FadeEnd), 0.0f, 1.0f);
    }

    if (Seconds >= FadeEnd)
    {
        return 0.0f;
    }

    return Seconds >= FadeStart ? 1.0f - (Seconds - FadeStart) / (FadeEnd - FadeStart) : 1.0f;
}

static uint32_t GetMapSize(uint8_t Resolution) noexcept
{
    static constexpr uint32_t kSizes[] = { 1024, 512, 256 };

    return kSizes[std::min<size_t>(Resolution, std::size(kSizes) - 1)];
}

static CVector ToVector(const float (&Values)[3]) noexcept
{
    return { Values[0], Values[1], Values[2] };
}

/** @brief Where a command puts it, or its curves, which know nothing of the command's place. */
static EventPlace GetPlace(const EventCutLight& Source, const EventPlaceCurves* pCurves, float Frame) noexcept
{
    EventPlace Place;
    Place.m_Offset = ToVector(Source.m_Position) + ToVector(Source.m_Offset);
    Place.m_Angles = ToVector(Source.m_Rotation);

    if (pCurves != nullptr)
    {
        const auto Get = [pCurves, Frame](size_t First) -> CVector
        {
            return { pCurves->m_Curves[First].Evaluate(Frame), pCurves->m_Curves[First + 1].Evaluate(Frame),
                     pCurves->m_Curves[First + 2].Evaluate(Frame) };
        };

        Place.m_Offset = Get(0);
        Place.m_Angles = Get(3);
    }

    Place.m_Angles = Place.m_Angles * kRadiansPerDegree;

    return Place;
}

std::optional<SpotLight> EventLights::Describe(const Entry& Listed, float Now) const
{
    const EventCutLight& Source = *Listed.m_pLight;
    const float Frame = Now / kSecondsPerFrame;
    const EventPlace Place = GetPlace(Source, Listed.m_pPlace, Frame);
    CMatrix Matrix = Place.GetMatrix();
    SpotLight Light;

    if (Source.m_Kind == EventCutLight::Kind::SpotPath)
    {
        const float Ahead = static_cast<float>(Source.m_PathFramesAhead) * kSecondsPerFrame;
        const std::optional<CEmtLightPlayer::Light> Moved =
            Source.m_PathFile.Get() != nullptr ? m_Paths.GetLight(Source.m_PathFile.Get(), Now + Ahead) : std::nullopt;

        if (!Moved)
        {
            return std::nullopt;
        }

        // The two rotations one after the other, and both places together. The command's own are 0 in all scenes, so the order was not seen.
        Matrix = Moved->m_Matrix * tp::K_MATH::MakeTransform({}, tp::K_MATH::MakeRotation(Place.m_Angles), 1.0f);
        const CVector Position = Moved->m_Matrix.GetColumn(tp::K_MATH::kTranslationColumn) + Place.m_Offset;
        Matrix.m_Rows[0][tp::K_MATH::kTranslationColumn] = Position.m_X;
        Matrix.m_Rows[1][tp::K_MATH::kTranslationColumn] = Position.m_Y;
        Matrix.m_Rows[2][tp::K_MATH::kTranslationColumn] = Position.m_Z;
        std::ranges::copy(Moved->m_Color, Light.m_Color);
        Light.m_Color[std::size(Light.m_Color) - 1] = 1.0f;
        Light.m_Range = Moved->m_Range;
        Light.m_Intensity = Moved->m_Intensity;
        Light.m_InnerAngle = Moved->m_InnerAngle;
        Light.m_OuterAngle = Moved->m_InnerAngle + Moved->m_Softness * 0.5f;
    }
    else
    {
        std::ranges::copy(Source.m_Color, Light.m_Color);
        Light.m_Range = Source.m_Range;
        Light.m_Intensity = Source.m_Intensity;
        Light.m_InnerAngle = Source.m_InnerAngle * kRadiansPerDegree;
        Light.m_OuterAngle = Source.m_OuterAngle * kRadiansPerDegree;
    }

    // With a curve the command's own brightness does not count, and it does not fade.
    if (Listed.m_pIntensity != nullptr)
    {
        Light.m_Intensity = std::max(Listed.m_pIntensity->m_Curves[0].Evaluate(Frame), 0.0f);
    }
    else if (Source.m_bHasIntensityCurve == 0)
    {
        Light.m_Intensity *= GetEventLightFade(Now, static_cast<float>(Source.m_FadeStart) * kSecondsPerFrame,
                                               static_cast<float>(Source.m_FadeEnd) * kSecondsPerFrame);
    }

    // It shines down along its own y, but one of an animation against its z (0x140397930, read).
    const int Axis = Source.m_Kind == EventCutLight::Kind::SpotPath ? tp::K_MATH::kForwardColumn : tp::K_MATH::kUpColumn;
    Light.m_Position = Matrix.GetColumn(tp::K_MATH::kTranslationColumn);
    Light.m_Direction = Matrix.GetColumn(Axis) * -1.0f;
    Light.m_OuterAngle = std::max(Light.m_OuterAngle, Light.m_InnerAngle + kLeastSoftness);
    Light.m_Group = kSceneGroup;

    return Light;
}

void EventLights::Shine(int32_t Cut, float SceneSeconds, float CutSeconds) const
{
    std::vector<PointLight> Points;
    std::vector<SpotLight> Spots;

    for (const Entry& Listed : m_Lights)
    {
        const EventCutLight& Source = *Listed.m_pLight;
        const float Now = Listed.m_Cut == 0 ? SceneSeconds : CutSeconds;
        const bool IsOn = static_cast<float>(Source.m_StartFrame) * kSecondsPerFrame <= Now &&
                          Now <= static_cast<float>(Source.m_EndFrame) * kSecondsPerFrame;

        if ((Listed.m_Cut != 0 && Listed.m_Cut != Cut) || !IsOn)
        {
            continue;
        }

        const std::optional<SpotLight> Described = Describe(Listed, Now);

        if (!Described)
        {
            continue;
        }

        if (Source.m_Kind == EventCutLight::Kind::PointFixed)
        {
            PointLight& Light = Points.emplace_back();
            Light.m_Position = Described->m_Position;
            std::ranges::copy(Described->m_Color, Light.m_Color);
            Light.m_Range = Described->m_Range;
            Light.m_Intensity = Described->m_Intensity;
            Light.m_Group = kSceneGroup;
            continue;
        }

        SpotLight& Light = Spots.emplace_back(*Described);
        Light.m_bCastsShadow = Source.m_bCastsShadow != 0;
        Light.m_ShadowMapSize = GetMapSize(Source.m_Resolution);
        Light.m_ConstantBias = Source.m_ConstantBias;
        Light.m_SlopeScaleBias = Source.m_SlopeScaleBias;
        Light.m_NormalOffsetScale = Source.m_NormalOffset;
        Light.m_CameraBias = Source.m_CameraBias;
    }

    CLightMan::GetInstance().SetSceneLights(std::move(Points), std::move(Spots));
}
