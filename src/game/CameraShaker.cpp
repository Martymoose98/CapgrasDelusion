#include "game/CameraShaker.h"

#include <algorithm>
#include <span>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/BuddyTurn.h"
#include "game/CCamera.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

static constexpr const char* kPack = "param/camera/camera_shake_param";
static constexpr const char* kFile = "camera_shake_param.bxon";

camera_shaker& camera_shaker::GetInstance(void)
{
    static camera_shaker s_Instance;

    return s_Instance;
}

void camera_shaker::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPack);
    }
}

void camera_shaker::Finalize(void) noexcept
{
    m_Rows.clear();
    m_ShortRows.clear();
    m_bHasTable = false;
    m_Files.Reset();
}

void camera_shaker::ReadTable(void)
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kFile))) : nullptr;
    const auto* const pTable = pFile != nullptr ? pFile->GetPayload<CameraShakeParamPackage>() : nullptr;

    if (pTable == nullptr)
    {
        return;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());

    if (Bytes.ContainsArray(pTable->m_ShortRows.Get(), pTable->m_ShortRowCount) &&
        Bytes.ContainsArray(pTable->m_Rows.Get(), pTable->m_RowCount))
    {
        TakeTable(*pTable);
    }
}

void camera_shaker::TakeTable(const CameraShakeParamPackage& Table)
{
    m_Rows.clear();
    m_ShortRows.clear();

    for (const CameraShakeRow& Row : std::span(Table.m_Rows.Get(), Table.m_RowCount))
    {
        m_Rows[Row.m_Hash] = { Row.m_Param, Row.m_Near, Row.m_Far, Row.m_bAlways != 0 };
    }

    for (const CameraShakeShortRow& Row : std::span(Table.m_ShortRows.Get(), Table.m_ShortRowCount))
    {
        Entry Converted;
        Converted.m_Param.m_Place = { Row.m_Seconds, Row.m_Speed, Row.m_Bend, { Row.m_Amplitude, Row.m_Amplitude, 0.0f } };
        Converted.m_Param.m_Turn = {};
        m_ShortRows[Row.m_Hash] = Converted;
    }

    m_Farthest = Table.m_Farthest;
    m_bHasTable = true;
}

bool camera_shaker::ShakeByName(const char* pName, ShakeLayer Layer, const tp::K_MATH::CVector* pPlace)
{
    if (snow::BuddyTurn::IsOn())
    {
        return false;
    }

    if (!m_bHasTable)
    {
        ReadTable();
    }

    const uint32_t Hash = tp::fnd::HashText(pName);

    if (const auto Found = m_Rows.find(Hash); Found != m_Rows.end())
    {
        return ShakeBy(Found->second, Layer, pPlace);
    }

    if (const auto Found = m_ShortRows.find(Hash); Found != m_ShortRows.end())
    {
        return ShakeBy(Found->second, Layer, pPlace);
    }

    capgras::Log("there is no shake called %s", pName);

    return false;
}

bool camera_shaker::ShakeBy(const Entry& Row, ShakeLayer Layer, const tp::K_MATH::CVector* pPlace)
{
    CameraManager& Cameras = CameraManager::GetInstance();
    const CCamera* const pCamera = Cameras.GetActive();

    if (!Row.m_bAlways && m_bHasTable && pCamera != nullptr && !pCamera->IsNearEnoughToShake(m_Farthest))
    {
        return false;
    }

    float Strength = 1.0f;

    if (pPlace != nullptr && Row.m_Near > 0.0f && pCamera != nullptr)
    {
        const float Far = std::max(Row.m_Near, Row.m_Far);
        const float Distance = tp::K_MATH::GetLength(*pPlace - pCamera->GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn));
        Strength = Far == Row.m_Near ? 0.0f : 1.0f - (std::clamp(Distance, Row.m_Near, Far) - Row.m_Near) / (Far - Row.m_Near);
    }

    Cameras.GetShakes().Start(Layer, Row.m_Param, Strength);

    return true;
}
