#include "game/GroundMaterials.h"

#include <algorithm>
#include <span>

#include "capgras/ByteRange.h"
#include "game/AssetManager.h"
#include "game/CActor.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

/** @brief The payload of ground_material_app.bxon. The type's name and number are the file's. */
struct GroundMaterialPackage
{
    static constexpr uint32_t kTypeId = 0x71C9371E;

    /** @brief One name for every material. Empty: nothing is heard. */
    struct StepSounds
    {
        tp::xon::hash_utf8_ptr m_Name;
        tp::fnd::RelPtr<char> m_Sounds[static_cast<size_t>(GroundMaterial::Count)];
    };

    uint32_t m_EffectCount; // sets of effects, which are read elsewhere (0x14063C980)
    tp::fnd::RelPtr<uint8_t> m_Effects;
    uint32_t m_SoundCount;
    tp::fnd::RelPtr<StepSounds> m_Sounds; // by hash
};

static_assert(sizeof(GroundMaterialPackage::StepSounds) == 68);

static constexpr const char* kParamPack = "param/xon/player_param";
static constexpr const char* kMaterialFile = "ground_material_app.bxon";

GroundMaterials& GroundMaterials::GetInstance(void)
{
    static GroundMaterials s_Instance;

    return s_Instance;
}

void GroundMaterials::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

const char* GroundMaterials::FindStepSound(const char* SetName, GroundMaterial Material) const noexcept
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kMaterialFile))) : nullptr;
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<GroundMaterialPackage>() : nullptr;

    if (pPackage == nullptr || Material >= GroundMaterial::Count)
    {
        return nullptr;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());

    if (!Bytes.ContainsArray(pPackage->m_Sounds.Get(), pPackage->m_SoundCount))
    {
        return nullptr;
    }

    const std::span<const GroundMaterialPackage::StepSounds> Sets(pPackage->m_Sounds.Get(), pPackage->m_SoundCount);
    const uint32_t Hash = tp::fnd::HashTextPtr(SetName).GetHash();
    const auto Found = std::find_if(Sets.begin(), Sets.end(), [Hash](const auto& Set) { return Set.m_Name.m_Hash == Hash; });
    const char* const Sound = Found != Sets.end() ? Found->m_Sounds[static_cast<size_t>(Material)].Get() : nullptr;

    return Sound != nullptr && Bytes.ContainsText(Sound) && *Sound != '\0' ? Sound : nullptr;
}

void GroundMaterials::PlayStep(CActor& Actor, const char* SetName) const
{
    static constexpr int32_t kLastMaterial = static_cast<int32_t>(GroundMaterial::Count) - 1;

    const int32_t Material = std::clamp(Actor.GetFloor().m_Material, 0, kLastMaterial);

    if (const char* const Sound = FindStepSound(SetName, static_cast<GroundMaterial>(Material)))
    {
        Actor.PlaySe(Sound);
    }
}

} // namespace snow
