#include "game/GameDifficult.h"

#include <algorithm>
#include <iterator>

#include "game/AssetManager.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

static constexpr const char* kParamPack = "param/xon/game_difficult"; // 0x1412FE4B8
static constexpr const char* kParamFile = "game_difficult.bxon";      // 0x140C84AF0

/** @brief What normal is in the file, too, as far as it is known. */
static constexpr DifficultParam MakeUnchanged(void) noexcept
{
    DifficultParam Result = {};
    Result.m_PlayerLife = 1.0f;
    Result.m_MagicRecovery = 1.0f;
    Result.m_Unknown08 = 1.0f;
    Result.m_Enemy = { 1.0f, 1.0f, 1.0f };
    Result.m_LateEnemy = Result.m_Enemy;
    Result.m_LieLeast = 1.0f;
    Result.m_LieMost = 1.0f;
    Result.m_AttackWish = 1.0f;
    std::fill(std::begin(Result.m_Unknown2C), std::end(Result.m_Unknown2C), 1.0f);
    Result.m_MarkerSeconds = 1.0f;
    std::fill(std::begin(Result.m_Unknown40), std::end(Result.m_Unknown40), 1.0f);

    return Result;
}

GameDifficult& GameDifficult::GetInstance(void)
{
    static GameDifficult s_Instance;

    return s_Instance;
}

void GameDifficult::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

const DifficultParam& GameDifficult::Get(void) const noexcept
{
    static constexpr DifficultParam kUnchanged = MakeUnchanged();

    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kParamFile))) : nullptr;
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<DifficultParamPackage>() : nullptr;

    return pPackage != nullptr ? pPackage->m_Levels[static_cast<uint32_t>(m_Level)] : kUnchanged;
}

} // namespace snow
