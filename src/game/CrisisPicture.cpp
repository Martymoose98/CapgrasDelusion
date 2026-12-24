#include "game/CrisisPicture.h"

#include "capgras/ByteRange.h"
#include "game/AssetManager.h"
#include "game/CEventMan.h"
#include "game/CameraShaker.h"
#include "game/PadShakes.h"
#include "game/ScreenEffects.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

static constexpr const char* kPack = "ui/ui_common_param"; // 0x1412DDAD8
static constexpr const char* kFile = "ui_crisis_param.bxon";

CrisisPicture& CrisisPicture::GetInstance(void)
{
    static CrisisPicture s_Instance;

    return s_Instance;
}

void CrisisPicture::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPack);
    }
}

void CrisisPicture::Finalize(void) noexcept
{
    m_Files = {};
    m_bIsOn = false;
}

const UICrisisParam* CrisisPicture::FindParam(void) const noexcept
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kFile))) : nullptr;
    const auto* const pParam = pFile != nullptr ? pFile->GetPayload<UICrisisParam>() : nullptr;

    if (pParam == nullptr)
    {
        return nullptr;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());

    return Bytes.ContainsText(pParam->m_Shake.Get()) ? pParam : nullptr;
}

void CrisisPicture::Update(float Seconds, float LifeShare)
{
    static constexpr float kLittle = 0.3f; // 0x1404447B0

    ScreenEffects& Picture = ScreenEffects::GetInstance();
    const UICrisisParam* const pParam = FindParam();
    const bool IsNear = m_bIsShown && pParam != nullptr && LifeShare > 0.0f && LifeShare < kLittle;

    if (!IsNear)
    {
        if (m_bIsOn)
        {
            Picture.SetLessColor(false);
        }

        m_bIsOn = false;

        return;
    }

    if (!m_bIsOn)
    {
        m_bIsOn = true;
        m_Seconds = 0.0f;

        // Not in a scene: ours, for retail's two switches that were not followed (0x144B1C992 and 0x144B1C9A4).
        if (!CEventMan::GetInstance().IsRunning())
        {
            camera_shaker::GetInstance().ShakeByName(pParam->m_Shake.Get(), ShakeLayer::Hit);
            PadShakes::GetInstance().Play(pParam->m_Pad.Get());
            HitStop::GetInstance().Start(pParam->m_HitStop, nullptr);
            Picture.SetCameraBlur(pParam->m_BlurSeconds, pParam->m_BlurStrength, pParam->m_BlurDecay);
        }
    }

    m_Seconds += Seconds;
    Picture.SetLessColor(true, m_Seconds < pParam->m_SecondsToLater ? pParam->m_FirstColor : pParam->m_LaterColor);
}

} // namespace snow
