#include "game/PadShakes.h"

#include <algorithm>
#include <span>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/GameRandom.h"
#include "libtp/fnd/Hash.h"
#include "libtp/hid/Pad.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

static constexpr const char* kPack = "param/xon/pad_shake";
static constexpr const char* kFile = "pad_shake_param.bxon";

PadShakes& PadShakes::GetInstance(void)
{
    static PadShakes s_Instance;

    return s_Instance;
}

void PadShakes::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPack);
    }
}

void PadShakes::Finalize(void) noexcept
{
    StopAll();
    m_Rows.clear();
    m_Files.Reset();
}

void PadShakes::ReadTable(void)
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kFile))) : nullptr;
    const auto* const pTable = pFile != nullptr ? pFile->GetPayload<PadShakeParamPackage>() : nullptr;

    if (pTable == nullptr || !capgras::ByteRange(pFile->GetHeader().data(), pFile->GetHeader().size())
                                  .ContainsArray(pTable->m_Rows.Get(), pTable->m_Count))
    {
        return;
    }

    for (const PadShakeParam& Row : std::span(pTable->m_Rows.Get(), pTable->m_Count))
    {
        m_Rows.insert_or_assign(Row.m_Hash, &Row);
    }
}

void PadShakes::Play(const char* pName)
{
    if (pName == nullptr || *pName == '\0')
    {
        return;
    }

    if (m_Rows.empty())
    {
        ReadTable();
    }

    if (const auto Found = m_Rows.find(tp::fnd::HashTextPtr(pName).GetHash()); Found != m_Rows.end())
    {
        Play(*Found->second);
    }
    else if (!m_Rows.empty())
    {
        capgras::Log("the pad does not know how to shake as %s", pName);
    }
}

void PadShakes::Play(const PadShakeParam& What)
{
    const auto Vary = [&What](float Strength)
    {
        const float More = What.m_Spread > 0.0f ? GameRandom::GetFloat(-What.m_Spread, What.m_Spread) : 0.0f;

        return std::clamp(Strength + More, 0.0f, 1.0f);
    };

    Add(Motor_Low, Vary(What.m_LowStrength), What.m_LowRise, What.m_Seconds, What.m_LowFall, What.m_bGoesOn != 0);
    Add(Motor_High, Vary(What.m_HighStrength), What.m_HighRise, What.m_Seconds, What.m_HighFall, What.m_bGoesOn != 0);
}

void PadShakes::Add(Motor Which, float Strength, float Rise, float Seconds, float Fall, bool GoesOn) noexcept
{
    if (Strength <= 0.0f)
    {
        return;
    }

    std::array<Shake, kMostAtOnce>& All = m_Shakes[Which];
    auto Place = std::find_if(All.begin(), All.end(), [](const Shake& Next) { return !Next.m_bIsActive; });

    if (Place == All.end())
    {
        // One that goes on by itself is not taken away.
        const auto GetRest = [](const Shake& Next) { return Next.m_bGoesOn ? Next.m_End + 1e6f : Next.m_End - Next.m_Time; };
        Place = std::min_element(All.begin(), All.end(),
                                 [&GetRest](const Shake& First, const Shake& Second) { return GetRest(First) < GetRest(Second); });

        if (Place->m_bGoesOn)
        {
            return;
        }
    }

    *Place = { Strength, 0.0f, Rise, Rise + Seconds, Rise + Seconds + Fall, GoesOn, true };
}

void PadShakes::StopAll(void) noexcept { m_Shakes = {}; }

float PadShakes::Shake::GetStrength(void) const noexcept
{
    if (!m_bIsActive || m_Time <= 0.0f)
    {
        return 0.0f;
    }

    if (m_Time < m_RiseEnd)
    {
        return m_Strength * m_Time / m_RiseEnd;
    }

    if (m_Time <= m_FallBegin || m_bGoesOn)
    {
        return m_Strength;
    }

    return m_Time < m_End ? m_Strength * (1.0f - (m_Time - m_FallBegin) / (m_End - m_FallBegin)) : 0.0f;
}

float PadShakes::GetStrength(Motor Which) const noexcept
{
    float Strongest = 0.0f;

    for (const Shake& Next : m_Shakes[Which])
    {
        Strongest = std::max(Strongest, Next.GetStrength());
    }

    return Strongest;
}

void PadShakes::Update(float Seconds, bool IsAllowed)
{
    static constexpr uint32_t kFirstPad = 0;

    for (std::array<Shake, kMostAtOnce>& All : m_Shakes)
    {
        for (Shake& Next : All)
        {
            Next.m_Time += Next.m_bIsActive ? Seconds : 0.0f;
            Next.m_bIsActive = Next.m_bIsActive && (Next.m_bGoesOn || Next.m_Time < Next.m_End);
        }
    }

    const bool Runs = IsAllowed && m_bIsEnabled;
    tp::hid::GetPadDevice().SetMotors(kFirstPad, Runs ? GetStrength(Motor_Low) : 0.0f, Runs ? GetStrength(Motor_High) : 0.0f);
}

} // namespace snow
