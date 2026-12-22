#include "game/GroundMaterials.h"

#include <algorithm>
#include <span>

#include "capgras/ByteRange.h"
#include "game/AssetManager.h"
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

    /** @brief One look for every material. */
    struct StepEffects
    {
        tp::xon::hash_utf8_ptr m_Name;
        EffectLook m_Looks[static_cast<size_t>(GroundMaterial::Count)];
    };

    uint32_t m_EffectCount;
    tp::fnd::RelPtr<StepEffects> m_Effects; // by hash
    uint32_t m_SoundCount;
    tp::fnd::RelPtr<StepSounds> m_Sounds; // by hash
};

static_assert(sizeof(GroundMaterialPackage::StepEffects) == 1088 && sizeof(GroundMaterialPackage::StepSounds) == 68);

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

/** @brief The file, while it is there and whole. Ours. */
struct OpenTable
{
    explicit OpenTable(const tp::res::ResourcePack* pFiles)
    {
        if (pFiles != nullptr && pFiles->IsReady())
        {
            m_pFile = dynamic_cast<const tp::xon::ResXon*>(pFiles->Find(tp::fnd::HashTextPtr(kMaterialFile)));
            m_pPackage = m_pFile != nullptr ? m_pFile->GetPayload<GroundMaterialPackage>() : nullptr;
        }
    }

    /** @brief One of the Count sets behind First, or null. */
    template <typename T>
    const T* FindSet(const T* First, uint32_t Count, const char* Name) const noexcept
    {
        if (Name == nullptr || !GetBytes().ContainsArray(First, Count))
        {
            return nullptr;
        }

        const std::span<const T> Sets(First, Count);
        const uint32_t Hash = tp::fnd::HashTextPtr(Name).GetHash();
        const auto Found = std::find_if(Sets.begin(), Sets.end(), [Hash](const T& Set) { return Set.m_Name.m_Hash == Hash; });

        return Found != Sets.end() ? &*Found : nullptr;
    }

    /** @brief Whether something can be read there that is no empty text. */
    bool IsName(const char* Text) const noexcept { return Text != nullptr && GetBytes().ContainsText(Text) && *Text != '\0'; }

    capgras::ByteRange GetBytes(void) const noexcept { return { m_pFile->GetHeader().data(), m_pFile->GetHeader().size() }; }

    const tp::xon::ResXon* m_pFile = nullptr;
    const GroundMaterialPackage* m_pPackage = nullptr;
};

GroundMaterial GroundMaterials::ToMaterial(int32_t Number) noexcept
{
    return static_cast<GroundMaterial>(std::clamp(Number, 0, static_cast<int32_t>(GroundMaterial::Count) - 1));
}

void GroundMaterials::EndMap(void) noexcept
{
    m_Settings.m_bIgnoresWater = false;
    m_Settings.m_bHidesFootEffects = false;
}

const EffectLook* GroundMaterials::FindEffect(const char* SetName, GroundMaterial Material) const noexcept
{
    const OpenTable Table(m_Files.Get());

    if (Table.m_pPackage == nullptr || Material >= GroundMaterial::Count)
    {
        return nullptr;
    }

    const auto* const pSet = Table.FindSet(Table.m_pPackage->m_Effects.Get(), Table.m_pPackage->m_EffectCount, SetName);
    const EffectLook* const pLook = pSet != nullptr ? &pSet->m_Looks[static_cast<size_t>(Material)] : nullptr;

    return pLook != nullptr && Table.IsName(pLook->m_Name.Get()) ? pLook : nullptr;
}

const char* GroundMaterials::FindStepSound(const char* SetName, GroundMaterial Material) const noexcept
{
    const OpenTable Table(m_Files.Get());

    if (Table.m_pPackage == nullptr || Material >= GroundMaterial::Count)
    {
        return nullptr;
    }

    const auto* const pSet = Table.FindSet(Table.m_pPackage->m_Sounds.Get(), Table.m_pPackage->m_SoundCount, SetName);
    const char* const Sound = pSet != nullptr ? pSet->m_Sounds[static_cast<size_t>(Material)].Get() : nullptr;

    return Table.IsName(Sound) ? Sound : nullptr;
}

} // namespace snow
