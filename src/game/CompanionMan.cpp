#include "game/CompanionMan.h"

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/AssetManager.h"

CompanionMan& CompanionMan::GetInstance(void)
{
    static CompanionMan s_Instance;

    return s_Instance;
}

void CompanionMan::Load(void)
{
    static constexpr const char* kKaine = "snow/chara/kaine010";

    if (!m_Model)
    {
        m_Model = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kKaine);
    }
}

void CompanionMan::BeginMap(const CActor& Player)
{
    CActor* const pMade = ActorMan::GetInstance().Create(ActorMan::ClassNumber::Kaine, Player.GetMatrix());
    auto* const pKaine = dynamic_cast<CActorPartner*>(pMade);
    m_Kaine = {};

    if (pKaine == nullptr)
    {
        return;
    }

    if (!m_Model || !pKaine->SetModel(m_Model))
    {
        capgras::Log("Kaine's model is not there");
        ActorMan::GetInstance().Remove(*pKaine, true);
        return;
    }

    m_Kaine = pKaine->GetHandle();
    pKaine->Accompany(Player);
    pKaine->AppearNearPlayer();
    Show();
}

void CompanionMan::EndMap(void) noexcept { m_Kaine = {}; }

CActorPartner* CompanionMan::Find(Who Which) const noexcept
{
    return Which == Who::Kaine ? static_cast<CActorPartner*>(CActor::Find(m_Kaine)) : nullptr;
}

void CompanionMan::SetPresent(Who Which, bool Value) noexcept
{
    if (Which == Who::Kaine)
    {
        m_bIsKainePresent = Value;
        Show();
    }
}

void CompanionMan::SetKainePlayed(bool Value) noexcept
{
    m_bIsKainePlayed = Value;
    Show();
}

void CompanionMan::Show(void) noexcept
{
    if (CActorPartner* const pKaine = Find(Who::Kaine))
    {
        pKaine->SetActive(m_bIsKainePresent && !m_bIsKainePlayed);
        pKaine->SetShown(m_bIsKainePresent && !m_bIsKainePlayed);
    }
}

void CompanionMan::Finalize(void) noexcept
{
    EndMap();
    m_Model.Reset();
}
