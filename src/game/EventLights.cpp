#include "game/EventLights.h"

#include <algorithm>
#include <iterator>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/EventSceneText.h"

using tp::K_MATH::CVector;

static constexpr float kSecondsPerFrame = 1.0f / 60.0f;
static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
static constexpr float kLeastSoftness = 0.000017453292f; // between the two angles of a cone: a thousandth of a degree, 0x140397930
static constexpr uint8_t kSceneGroup = 5; // of CLightMan's, for all lights of scenes

void EventLights::Add(const EventCutLight& Light, int32_t Cut)
{
    m_Lights.push_back({ &Light, Cut });
}

void EventLights::Clear(void)
{
    m_Lights.clear();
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

        if (Source.m_Kind != EventCutLight::Kind::PointFixed && Source.m_Kind != EventCutLight::Kind::SpotFixed)
        {
            capgras::NotBuilt(0x140397930, "lights of a scene that move, or that hang on somebody");
            continue;
        }

        if (Source.m_bHasIntensityCurve != 0 || Source.m_bHasPlaceCurve != 0)
        {
            capgras::NotBuilt(0x1407CD690, "lights of a scene that go by a curve");
        }

        EventPlace Place;
        Place.m_Offset = ToVector(Source.m_Position) + ToVector(Source.m_Offset);
        Place.m_Angles = ToVector(Source.m_Rotation) * kRadiansPerDegree;

        const float Fade = GetEventLightFade(Now, static_cast<float>(Source.m_FadeStart) * kSecondsPerFrame,
                                             static_cast<float>(Source.m_FadeEnd) * kSecondsPerFrame);

        if (Source.m_Kind == EventCutLight::Kind::PointFixed)
        {
            PointLight& Light = Points.emplace_back();
            Light.m_Position = Place.m_Offset;
            std::copy_n(Source.m_Color, std::size(Light.m_Color), Light.m_Color);
            Light.m_Range = Source.m_Range;
            Light.m_Intensity = Source.m_Intensity * Fade;
            Light.m_Group = kSceneGroup;
            continue;
        }

        // It shines down along its own y.
        SpotLight& Light = Spots.emplace_back();
        Light.m_Position = Place.m_Offset;
        Light.m_Direction = Place.GetMatrix().GetColumn(tp::K_MATH::kUpColumn) * -1.0f;
        std::copy_n(Source.m_Color, std::size(Light.m_Color), Light.m_Color);
        Light.m_Range = Source.m_Range;
        Light.m_Intensity = Source.m_Intensity * Fade;
        Light.m_InnerAngle = Source.m_InnerAngle * kRadiansPerDegree;
        Light.m_OuterAngle = std::max(Source.m_OuterAngle * kRadiansPerDegree, Light.m_InnerAngle + kLeastSoftness);
        Light.m_Group = kSceneGroup;
        Light.m_bCastsShadow = Source.m_bCastsShadow != 0;
        Light.m_ShadowMapSize = GetMapSize(Source.m_Resolution);
        Light.m_ConstantBias = Source.m_ConstantBias;
        Light.m_SlopeScaleBias = Source.m_SlopeScaleBias;
        Light.m_NormalOffsetScale = Source.m_NormalOffset;
        Light.m_CameraBias = Source.m_CameraBias;
    }

    CLightMan::GetInstance().SetSceneLights(std::move(Points), std::move(Spots));
}
