#include "game/EventCurves.h"

#include <algorithm>

#include "capgras/ByteRange.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

void EventCurves::Set(const tp::res::ResourcePack* pFiles) noexcept
{
    const auto* const pFile =
        pFiles != nullptr ? dynamic_cast<const tp::xon::ResXon*>(pFiles->Find(tp::fnd::HashTextPtr("event_curve.bxon"))) : nullptr;
    m_pPackage = pFile != nullptr ? pFile->GetPayload<EventCurveParamPackage>() : nullptr;
    m_File = pFile != nullptr ? pFile->GetHeader() : std::span<const uint8_t>();
}

template <typename Set>
static const Set* FindSet(const EventCurveParamPackage::List<Set>& List, const char* Name, std::span<const uint8_t> File) noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());
    const bool HasName = Name != nullptr && *Name != '\0';

    if (!HasName || List.m_Count <= 0 || !Bytes.ContainsArray(List.m_Sets.Get(), static_cast<uint32_t>(List.m_Count)))
    {
        return nullptr;
    }

    const std::span<const Set> Sets(List.m_Sets.Get(), static_cast<size_t>(List.m_Count));
    const auto Found = std::ranges::find(Sets, tp::fnd::HashText(Name), &Set::m_Hash);

    const auto IsWhole = [&Bytes](const tp::K_MATH::KeyCurve& Curve)
    { return Curve.m_KeyCount >= 0 && Bytes.ContainsArray(Curve.m_Keys.Get(), static_cast<uint32_t>(Curve.m_KeyCount)); };

    return Found != Sets.end() && std::ranges::all_of(Found->m_Curves, IsWhole) ? &*Found : nullptr;
}

const EventLightCurve* EventCurves::FindLight(const char* Name) const noexcept
{
    return m_pPackage != nullptr ? FindSet(m_pPackage->m_Lights, Name, m_File) : nullptr;
}

const EventBlurCurves* EventCurves::FindBlur(const char* Name) const noexcept
{
    return m_pPackage != nullptr ? FindSet(m_pPackage->m_Blurs, Name, m_File) : nullptr;
}

const EventMaterialCurves* EventCurves::FindMaterial(const char* Name) const noexcept
{
    return m_pPackage != nullptr ? FindSet(m_pPackage->m_Materials, Name, m_File) : nullptr;
}

const EventPlaceCurves* EventCurves::FindPlace(const char* Name) const noexcept
{
    return m_pPackage != nullptr ? FindSet(m_pPackage->m_Places, Name, m_File) : nullptr;
}
