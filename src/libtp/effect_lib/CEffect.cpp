#include "libtp/effect_lib/CEffect.h"

#include <algorithm>
#include <cmath>

#include "capgras/Log.h"
#include "libtp/effect_lib/CEffectCrossParts.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/effect_lib/CEffectTraceParts.h"
#include "libtp/effect_lib/CEffectTwoPointTraceParts.h"
#include "libtp/eft/ResEfd.h"

namespace tp::effect_lib
{

using eft::EffectRecord;
using eft::EmitterRecord;
using eft::ParticleRecord;

static constexpr int32_t kFramesAfterEnd = 2;    // in 0x1408CF5B0
static constexpr uint32_t kLastPlaceCount = 34; // in 0x1408CF2A0

/** @brief The sizes of retail's classes for each kind (0x1407F9A30, read): the smallest that is large enough. */
static uint32_t GetCapacity(int32_t Kind, int32_t MaxCount) noexcept
{
    constexpr uint32_t kSprites[] = { 9, 32, 128, 320 };
    constexpr uint32_t kCrosses[] = { 128 };
    constexpr uint32_t kTraces[] = { 1, 4, 16, 32 };
    constexpr uint32_t kModels[] = { 1, 4, 16, 64 };
    constexpr uint32_t kTwoPointTraces[] = { 1 };
    constexpr uint32_t kCloths[] = { 1, 4, 8, 32 };

    const auto Choose = [MaxCount](const auto& Sizes) -> uint32_t
    {
        for (const uint32_t Size : Sizes)
        {
            if (MaxCount <= static_cast<int32_t>(Size))
            {
                return Size;
            }
        }

        return *std::rbegin(Sizes);
    };

    switch (Kind)
    {
    case ParticleRecord::Kind_Cross:
        return Choose(kCrosses);
    case ParticleRecord::Kind_Trace:
    case ParticleRecord::Kind_Trace5:
        return Choose(kTraces);
    case ParticleRecord::Kind_Model:
        return Choose(kModels);
    case ParticleRecord::Kind_TwoPointTrace:
        return Choose(kTwoPointTraces);
    case ParticleRecord::Kind_Cloth:
        return Choose(kCloths);
    default:
        return Choose(kSprites);
    }
}

CEffect::CEffect(CEffectMan& Manager, const eft::ResEfd& File, const EffectRecord& Record, const CMatrix& Transform, CEffectHandle Handle,
                 CEffectHandle Parent, EffectRandom& Seed)
    : m_Manager(Manager), m_Record(Record), m_Random(Seed.GetSeed()), m_Handle(Handle), m_Parent(Parent)
{
    constexpr int32_t kDefaultMaxCount = 32;
    m_bIsRoot = m_Record.m_bIsRoot != 0;
    SetTransform(Transform);
    m_LastPlaces.Reset(kLastPlaceCount);

    for (uint32_t Number = 0; Number < kLastPlaceCount; ++Number)
    {
        m_LastPlaces.Add(GetTranslation(m_Transform));
    }

    if (m_Record.m_SpeedSpread > 0.0f)
    {
        m_OwnSpeed = m_Random.DrawAround(m_Record.m_SpeedSpread) + 1.0f;
    }

    ChooseCommonSeed(File, Seed);

    for (uint32_t Index = 0; Index < EffectRecord::kEmitterCount; ++Index)
    {
        const EmitterRecord* const Emitter = File.GetEmitter(m_Record.m_Emitters[Index]);
        const ParticleRecord* const Particle = Emitter != nullptr ? File.GetParticle(Emitter->m_Particle) : nullptr;

        if (Particle == nullptr)
        {
            continue;
        }

        if (Emitter->m_bCommonSeed != 0)
        {
            m_Random.SetSeed(m_CommonSeed);
        }

        const int32_t MaxCount = Emitter->m_MaxCount > 0 ? Emitter->m_MaxCount : kDefaultMaxCount;
        const uint32_t Capacity = GetCapacity(Particle->m_Kind, MaxCount);

        if (Particle->m_Kind == ParticleRecord::Kind_Trace || Particle->m_Kind == ParticleRecord::Kind_Trace5)
        {
            m_Parts[Index] = std::make_unique<CEffectTraceParts>(*this, m_Manager, File, *Emitter, *Particle, Capacity);
        }
        else if (Particle->m_Kind == ParticleRecord::Kind_TwoPointTrace)
        {
            m_Parts[Index] = std::make_unique<CEffectTwoPointTraceParts>(*this, m_Manager, File, *Emitter, *Particle, Capacity);
        }
        else if (Particle->m_Kind == ParticleRecord::Kind_Cross)
        {
            m_Parts[Index] = std::make_unique<CEffectCrossParts>(*this, m_Manager, File, *Emitter, *Particle, Capacity);
        }
        else
        {
            m_Parts[Index] = std::make_unique<CEffectPartsBase>(*this, m_Manager, File, *Emitter, *Particle, Capacity);
        }

        m_Parts[Index]->Initialize(Transform);
        m_bHasChildren = m_bHasChildren || m_Parts[Index]->HasChildren();
    }

    Seed.Draw();
}

const Vector4& CEffect::GetLastPlace(uint32_t Number) const noexcept
{
    return m_LastPlaces.Get(kLastPlaceCount - 1 - std::min(Number, kLastPlaceCount - 1));
}

void CEffect::SetTracePoints(const TracePoints& Points)
{
    for (const auto& Parts : m_Parts)
    {
        if (Parts != nullptr)
        {
            Parts->SetTracePoints(Points);
        }
    }
}

void CEffect::SetTraceColors(const Vector4& First, const Vector4& Second)
{
    for (const auto& Parts : m_Parts)
    {
        if (Parts != nullptr)
        {
            Parts->SetTraceColors(First, Second);
        }
    }
}

void CEffect::ChooseCommonSeed(const eft::ResEfd& File, EffectRandom& Seed)
{
    uint32_t Seeds[EffectRecord::kSeedCount] = {};
    uint32_t Count = 0;

    // Not those of its own record: retail forgets to add its number (0x1407F9FA8, read), so the first effect of a file decides for all.
    for (const int32_t Fixed : File.GetEffect(0)->m_Seeds)
    {
        if (Fixed != 0)
        {
            Seeds[Count] = static_cast<uint32_t>(Fixed);
            ++Count;
        }
    }

    m_CommonSeed = Seed.GetSeed();
    m_OwnSeed = Seed.GetSeed();
    m_NoisePhase = Seed.GetSeed();

    if (Count > 0)
    {
        m_CommonSeed = Seeds[Seed.Draw() % Count];
        m_NoisePhase = m_CommonSeed;
    }
}

void CEffect::SetTransform(const CMatrix& Transform)
{
    if (m_Record.m_bPlaceOnly == 0)
    {
        m_Transform = Transform;
        return;
    }

    m_Transform = CMatrix();
    SetTranslation(m_Transform, GetTranslation(Transform));
}

void CEffect::Inherit(const CEffect& Parent) noexcept
{
    m_Color = Parent.m_Color;
    m_Scale = Parent.m_Scale;
    SetSpeed(Parent.m_Speed);
}

bool CEffect::IsLooping(void) const noexcept
{
    return IsRunning() && m_Record.m_bLoops != 0;
}

bool CEffect::CountDown(void) noexcept
{
    if (m_FramesLeft < 0)
    {
        return false;
    }

    --m_FramesLeft;

    return m_FramesLeft == 0;
}

Vector4 CEffect::GetColor(void) const noexcept
{
    return { m_Color.m_X, m_Color.m_Y, m_Color.m_Z, m_Color.m_W * m_Opacity };
}

void CEffect::Kill(void) noexcept
{
    if (m_FramesLeft < 0)
    {
        m_FramesLeft = kFramesAfterEnd;
    }
}

void CEffect::Stop(bool bNow)
{
    if (bNow && m_FramesLeft >= 0)
    {
        return;
    }

    if (IsRunning())
    {
        m_FadeTime = 0.0f;

        for (const auto& Parts : m_Parts)
        {
            if (Parts != nullptr)
            {
                Parts->StopBirths(bNow);
            }
        }
    }

    if (bNow)
    {
        Kill();
    }
}

void CEffect::StartChildren(void)
{
    for (const auto& Parts : m_Parts)
    {
        if (Parts != nullptr)
        {
            Parts->StartChildren();
        }
    }
}

void CEffect::Update(float Seconds)
{
    if (IsFinished())
    {
        return;
    }

    const float Passed = Seconds * (m_OwnSpeed * m_Speed);

    // Those that share a seed all begin with the same one, and the last of them leaves its own behind.
    const uint32_t CommonSeed = m_CommonSeed;

    for (const auto& Parts : m_Parts)
    {
        if (Parts == nullptr)
        {
            continue;
        }

        const bool bCommon = Parts->GetEmitter().m_bCommonSeed != 0;
        m_Random.SetSeed(bCommon ? CommonSeed : m_OwnSeed);
        Parts->Update(Passed, m_Transform, false);
        (bCommon ? m_CommonSeed : m_OwnSeed) = m_Random.GetSeed();
    }

    m_LastPlaces.Add(GetTranslation(m_Transform));
    m_RealTime += Seconds;
    m_Time += Passed;

    if (IsLooping())
    {
        if (m_Record.m_Length > 0.0f && m_Time >= m_Record.m_Length)
        {
            m_Time = 0.0f;

            for (const auto& Parts : m_Parts)
            {
                if (Parts != nullptr)
                {
                    Parts->Restart(m_Transform);
                }
            }

            return;
        }
    }
    else if (m_Time >= m_Record.m_Length && IsRunning())
    {
        Stop(false);
    }

    if (m_FadeTime >= 0.0f)
    {
        m_FadeTime += Passed;
        m_Opacity = m_Record.m_FadeOutTime <= m_FadeTime ? 0.0f : 1.0f - m_FadeTime / m_Record.m_FadeOutTime;

        if (m_Opacity <= 0.0f)
        {
            Kill();
        }
    }
}

bool CEffect::IsSeen(void) const noexcept
{
    const Vector4 Place = GetTranslation(m_Transform);

    if (m_Record.m_FarAway != EffectRecord::Unseen_Drawn)
    {
        const Vector4 Way = m_Manager.GetCameraPosition() - Place;

        if (Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z >= m_Record.m_SquaredDistance)
        {
            return false;
        }
    }

    if (m_Record.m_OutOfView == EffectRecord::Unseen_Drawn)
    {
        return true;
    }

    const Vector4 Middle = TransformPoint(m_Transform, ToVector(m_Record.m_Middle) * m_Scale);
    const float Largest = std::max({ m_Scale.m_X, m_Scale.m_Y, m_Scale.m_Z });

    return m_Manager.IsInPicture(Middle, m_Record.m_Radius * Largest);
}

float CEffect::GetSortDepth(void) const noexcept
{
    return TransformPoint(m_Manager.GetView(), GetTranslation(m_Transform)).m_Z + m_Record.m_SortOffset;
}

float CEffect::GetOpacityByDistance(void) const noexcept
{
    const float Distance = GetLength(GetTranslation(m_Transform) - m_Manager.GetCameraPosition());
    float Opacity = 1.0f;

    if (m_Record.m_NearFadeTo > 0.0f && Distance < m_Record.m_NearFadeTo)
    {
        const float From = m_Record.m_NearFadeFrom;
        Opacity = Distance <= From ? 0.0f : (Distance - From) / (m_Record.m_NearFadeTo - From);
    }

    if (m_Record.m_FarFadeTo > 0.0f && Distance > m_Record.m_FarFadeFrom)
    {
        const float To = m_Record.m_FarFadeTo;
        Opacity *= Distance >= To ? 0.0f : (To - Distance) / (To - m_Record.m_FarFadeFrom);
    }

    return Opacity;
}

void CEffect::Draw(EffectDrawLists& Lists, bool bHidden)
{
    Vector4 Color = GetColor();

    if (!bHidden)
    {
        const float Opacity = GetOpacityByDistance();
        Color.m_W *= Opacity;
        bHidden = Opacity <= 0.0f;
    }

    for (const auto& Parts : m_Parts)
    {
        if (Parts != nullptr && Parts->GetTime() >= Parts->GetEmitter().m_Delay && (!bHidden || Parts->IsDrawnHidden()))
        {
            Parts->SortByDistance();
            Parts->Draw(Color, Lists);
        }
    }
}

void CEffect::AddLights(std::vector<EffectLight>& Lights) const
{
    if (m_Record.m_bLights == 0 || IsFinished())
    {
        return;
    }

    for (const auto& Parts : m_Parts)
    {
        if (Parts != nullptr && Lights.size() < EffectDrawLists::kMaxLights)
        {
            AddLight(*Parts, Lights);
        }
    }
}

void CEffect::AddLight(const CEffectPartsBase& Parts, std::vector<EffectLight>& Lights) const
{
    const EmitterRecord& Emitter = Parts.GetEmitter();
    const bool bIsOver = Emitter.m_bOnce != 0 && Parts.GetRestartCount() > 0;
    const float Length = std::fabs(Emitter.m_LightLength);
    const float Passed = m_Time - Emitter.m_Delay;

    if (bIsOver || Passed < 0.0f || Length == 0.0f || (Emitter.m_LightLength > 0.0f && Passed > Length))
    {
        return;
    }

    float Time = Emitter.m_LightLength < 0.0f ? std::fmod(Passed, Length) : Passed;

    if (Emitter.m_bLightRandomStart != 0)
    {
        const float Start = static_cast<float>(GetNoisePhase() % static_cast<int32_t>(EffectRandom::kMask)) * EffectRandom::kPerNumber;
        Time = std::fmod(std::fabs(Start * Length) + Time, Length);
    }

    const CurvePlace Place = CurvePlace::Make(Time / Length * CurvePlace::kLastSample);
    const eft::ColorRecord* const Colors = Parts.GetFile().GetColors(Emitter.m_LightColors);

    // Retail works out the fading from the time that has passed, not from that within the round.
    float Intensity = Emitter.m_LightIntensity * Parts.EvaluateOrOne(Emitter.m_LightIntensityCurve, Place);
    Intensity *= Emitter.m_LightFadeIn > Passed ? std::min(Passed / Emitter.m_LightFadeIn, 1.0f) : 1.0f;
    Intensity *= Emitter.m_LightFadeOut > 0.0f ? std::min((Length - Passed) / Emitter.m_LightFadeOut, 1.0f) : 1.0f;

    EffectLight Light;
    Light.m_Position = TransformPoint(Parts.GetWorld(), ToVector(Emitter.m_Middle) * m_Scale);
    Light.m_Color = (Colors != nullptr ? Evaluate(*Colors, Place) : Vector4{ 1.0f, 1.0f, 1.0f, 1.0f }) * m_Color;
    Light.m_Intensity = Intensity * Parts.GetLightShareAt(Light.m_Position) * m_Opacity;
    Light.m_Range = Emitter.m_LightRange * Parts.EvaluateOrOne(Emitter.m_LightRangeCurve, Place) *
                    std::max({ m_Scale.m_X, m_Scale.m_Y, m_Scale.m_Z });

    Light.m_bIsPhysical = Emitter.m_bLightIsPhysical != 0;

    if (Light.m_Intensity > 0.0f && Light.m_Range > 0.0f)
    {
        Lights.push_back(Light);
    }
}

} // namespace tp::effect_lib
