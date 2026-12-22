#include "game/CurveManager.h"

#include "capgras/ByteRange.h"
#include "game/AssetManager.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

static constexpr const char* kPack = "param/xon/curve_param"; // 0x140C95338
static constexpr const char* kFile = "curve_param.bxon";      // 0x140C95350

CurveManager& CurveManager::GetInstance(void)
{
    static CurveManager s_Instance;

    return s_Instance;
}

void CurveManager::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPack);
    }
}

float CurveManager::Get(int32_t Number, float Time) const noexcept
{
    const bool IsThere = Number >= 0 && m_Files && m_Files->IsReady();
    const auto* const pFile = IsThere ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kFile))) : nullptr;
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<CurveParamPackage>() : nullptr;

    if (pPackage == nullptr || Number >= pPackage->m_Count)
    {
        return 0.0f;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());
    const CurveParamPackage::Entry* const pEntry = pPackage->m_Entries.Get() + Number;

    if (!Bytes.Contains(pEntry, sizeof(*pEntry)) || pEntry->m_Curve.m_KeyCount <= 0 ||
        !Bytes.ContainsArray(pEntry->m_Curve.m_Keys.Get(), static_cast<uint32_t>(pEntry->m_Curve.m_KeyCount)))
    {
        return 0.0f;
    }

    return pEntry->m_Curve.Evaluate(Time);
}

} // namespace snow
