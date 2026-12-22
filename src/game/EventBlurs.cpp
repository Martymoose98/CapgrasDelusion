#include "game/EventBlurs.h"

#include <numbers>

#include "game/EventActors.h"
#include "game/EventCurves.h"
#include "game/EventSceneLists.h"
#include "game/ScreenEffects.h"
#include "libtp/xon/ResXon.h"

using snow::ScreenEffects;

static constexpr float kFramesPerSecond = 60.0f;

/** @brief The part that all four share. */
template <typename Command>
static EventBlur MakeBlur(EventBlur::Kind Kind, const Command& Source) noexcept
{
    EventBlur Blur;
    Blur.m_Kind = Kind;
    Blur.m_Start = static_cast<float>(Source.m_StartFrame) / kFramesPerSecond;
    Blur.m_End = static_cast<float>(Source.m_EndFrame) / kFramesPerSecond;
    Blur.m_Strength = Source.m_Strength;

    return Blur;
}

bool IsEventBlur(uint32_t Type) noexcept
{
    return Type == EventCutCameraBlur::kType || Type == EventCutRadialBlur::kType || Type == EventCutDirectionBlur::kType ||
           Type == EventCutSteadyBlur::kType;
}

bool ReadEventBlur(const tp::fwk::ActionCommand& Command, EventBlock& Block)
{
    using Kind = EventBlur::Kind;

    switch (Command.m_Type)
    {
    case EventCutCameraBlur::kType:
    {
        const auto& Source = Command.As<EventCutCameraBlur>();
        EventBlur& Blur = Block.m_Blurs.emplace_back(MakeBlur(Kind::Camera, Source));
        Blur.m_Decay = Source.m_Decay;

        return true;
    }

    case EventCutRadialBlur::kType:
    {
        const auto& Source = Command.As<EventCutRadialBlur>();
        EventBlur& Blur = Block.m_Blurs.emplace_back(MakeBlur(Kind::Radial, Source));
        Blur.m_bIsOnScreen = true;
        Blur.m_Place = { Source.m_Place[0], Source.m_Place[1], 0.0f };
        Blur.m_Length = Source.m_Length;

        return true;
    }

    case EventCutDirectionBlur::kType:
    {
        const auto& Source = Command.As<EventCutDirectionBlur>();
        EventBlur& Blur = Block.m_Blurs.emplace_back(MakeBlur(Kind::Direction, Source));
        Blur.m_Angle = Source.m_Angle;
        Blur.m_Length = Source.m_Length;

        return true;
    }

    case EventCutSteadyBlur::kType:
    {
        const auto& Source = Command.As<EventCutSteadyBlur>();
        EventBlur& Blur = Block.m_Blurs.emplace_back(MakeBlur(Kind::Steady, Source));
        Blur.m_bIsDirection = Source.m_bIsDirection != 0;
        Blur.m_Place = { Source.m_Place[0], Source.m_Place[1], 0.0f };
        Blur.m_Length = Source.m_Length;
        Blur.m_DistancePower = Source.m_DistancePower;
        Blur.m_Curves = Source.m_bHasCurves != 0 && Source.m_Curves.Get() != nullptr ? Source.m_Curves.Get() : "";

        return true;
    }

    default:
        return false;
    }
}

static const EventBlurCurves* FindCurves(const EventBlur& Blur, const tp::res::ResourcePack* pFiles)
{
    if (Blur.m_Curves.empty() || pFiles == nullptr)
    {
        return nullptr;
    }

    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(pFiles->Find(tp::fnd::HashTextPtr("event_curve.bxon")));
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<EventCurveParamPackage>() : nullptr;

    return pPackage != nullptr ? pPackage->FindBlur(Blur.m_Curves.c_str(), pFile->GetHeader()) : nullptr;
}

/** @brief Its length is that of the shader: 0x14035C4F0 takes it as it is (read). */
static void TellSteadyBlur(const EventBlur& Blur, float Now, const tp::res::ResourcePack* pFiles)
{
    ScreenEffects::Blur Look = { Blur.m_Length, Blur.m_Strength, Blur.m_DistancePower };
    float X = Blur.m_Place.m_X;
    float Y = Blur.m_Place.m_Y;

    if (const EventBlurCurves* const pCurves = FindCurves(Blur, pFiles))
    {
        const auto Get = [pCurves, Frame = Now * kFramesPerSecond](EventBlurCurves::Number Which)
        { return pCurves->m_Curves[Which].Get(Frame); };

        X = Get(EventBlurCurves::Number_X);
        Y = Get(EventBlurCurves::Number_Y);
        Look = { Get(EventBlurCurves::Number_Length), Get(EventBlurCurves::Number_Strength), Get(EventBlurCurves::Number_DistancePower) };
    }

    ScreenEffects::GetInstance().SetSteadyBlur(X, Y, Look, Blur.m_bIsDirection);
}

static void StartBlur(const EventBlur& Blur)
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    ScreenEffects& Picture = ScreenEffects::GetInstance();
    const ScreenEffects::Blur Look = { Blur.m_Length * ScreenEffects::kLengthScale, Blur.m_Strength };
    const float Seconds = Blur.m_End - Blur.m_Start;

    switch (Blur.m_Kind)
    {
    case EventBlur::Kind::Camera:
        Picture.SetCameraBlur(Seconds, Blur.m_Strength, Blur.m_Decay);
        break;
    case EventBlur::Kind::Radial:
        Blur.m_bIsOnScreen ? Picture.SetRadialBlurOnScreen(Blur.m_Place.m_X, Blur.m_Place.m_Y, Look, Seconds)
                           : Picture.SetRadialBlur(Blur.m_Place, Look, Seconds);
        break;
    case EventBlur::Kind::CrossFade:
        Picture.SetCrossFade(Seconds);
        break;
    case EventBlur::Kind::Direction:
        Picture.SetDirectionBlur(Blur.m_Angle * kRadiansPerDegree, Look, Seconds);
        break;
    case EventBlur::Kind::Steady:
        break;
    }
}

void RunEventBlurs(const EventBlock& Block, float Now, float Before, bool IsFirst, const tp::res::ResourcePack* pFiles)
{
    for (const EventBlur& Blur : Block.m_Blurs)
    {
        if (Blur.m_Kind == EventBlur::Kind::Steady)
        {
            if (Now >= Blur.m_Start && Now <= Blur.m_End)
            {
                TellSteadyBlur(Blur, Now, pFiles);
            }
        }
        else if (IsEventDue(Blur.m_Start, Now, Before, IsFirst))
        {
            StartBlur(Blur);
        }
    }
}
