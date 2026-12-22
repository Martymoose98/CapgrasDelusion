#include "game/PlayableManager.h"

#include <algorithm>
#include <cctype>
#include <span>
#include <utility>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

static constexpr const char* kParamPack = "param/xon/player_param"; // 0x1412FDFF0
static constexpr const char* kSeedFile = "player_seed_app.bxon";    // 0x1412FE000

PlayableManager& PlayableManager::GetInstance(void)
{
    static PlayableManager s_Instance;

    return s_Instance;
}

void PlayableManager::Choose(std::string Name, uint32_t Clothes)
{
    m_Name = std::move(Name);
    m_Clothes = Clothes;
}

void PlayableManager::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

const PlayerSeed* PlayableManager::FindSeed(const char* Name) const noexcept
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kSeedFile))) : nullptr;
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<PlayerSeedPackage>() : nullptr;

    if (pPackage == nullptr)
    {
        return nullptr;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());

    if (!Bytes.ContainsArray(pPackage->m_Seeds.Get(), pPackage->m_Count))
    {
        return nullptr;
    }

    const std::span<const PlayerSeed> Seeds(pPackage->m_Seeds.Get(), pPackage->m_Count);
    const uint32_t Hash = tp::fnd::HashTextPtr(Name).GetHash();
    const auto Found = std::find_if(Seeds.begin(), Seeds.end(), [Hash](const PlayerSeed& Seed) { return Seed.m_Name.m_Hash == Hash; });

    return Found != Seeds.end() ? &*Found : nullptr;
}

/** @brief The model for the clothes; those that a player does not have look like the first. */
static const char* GetModelName(const PlayerSeed& Seed, uint32_t Clothes) noexcept
{
    const char* const pName = Seed.m_Models[Clothes < PlayerSeed::kClothes ? Clothes : 0].Get();

    return pName != nullptr && *pName != '\0' ? pName : Seed.m_Models[0].Get();
}

bool PlayableManager::LoadPlayer(void)
{
    const PlayerSeed* const pSeed = FindSeed(m_Name.c_str());

    if (pSeed == nullptr || GetModelName(*pSeed, m_Clothes) == nullptr)
    {
        capgras::Log("nobody is called %s among those who can be played", m_Name.c_str());
        return false;
    }

    std::string Name = std::string("snow/chara/") + GetModelName(*pSeed, m_Clothes);
    std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });
    m_Model = AssetManager::GetInstance().Load(AssetManager::Owner::Always, Name.c_str());

    return true;
}

bool PlayableManager::CreatePlayer(void)
{
    const PlayerSeed* const pSeed = FindSeed(m_Name.c_str());
    auto Made = std::make_unique<ActorPlayable>();

    if (pSeed == nullptr || !Made->SetModel(m_Model))
    {
        return false;
    }

    Made->SetSeed(*pSeed);
    m_Player = std::move(Made);

    return true;
}

void PlayableManager::Update(float Seconds)
{
    if (m_Player)
    {
        m_Player->PrepareExecute(Seconds * m_Player->GetSpeed());
        m_Player->Execute(Seconds * m_Player->GetSpeed());
    }
}

void PlayableManager::UpdateModel(float Seconds)
{
    if (m_Player)
    {
        m_Player->UpdateModel(Seconds * m_Player->GetSpeed());
        m_Player->LastUpdate(Seconds * m_Player->GetSpeed());
    }
}

void PlayableManager::Draw(void)
{
    if (m_Player && m_Player->IsShown())
    {
        m_Player->Draw();
    }
}

void PlayableManager::Finalize(void) noexcept
{
    m_Player.reset();
    m_Model.Reset();
    m_Files.Reset();
}

} // namespace snow
