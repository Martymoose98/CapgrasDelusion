#pragma once

#include <cstdint>

#include "capgras/ByteRange.h"
#include "libtp/effect_lib/EmtPlayer.h"
#include "libtp/eft/EfdRecords.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/Resource.h"

namespace tp::eft
{

/** @brief An .efd of a loaded PACK: the effects of an area, still in the tables of the older game. Class name from RTTI. */
class ResEfd final : public res::Resource
{
public:
    /** @brief Finds the tables. A damaged file has no effects. */
    void Init(void) override;
    void Release(void) override {}

    /** @brief By the name in the file, for example "efG_title_flower01"; null for none. */
    const EffectRecord* FindEffect(const char* Name) const noexcept;

    /** @brief The number of that effect, -1 for none. 0x14084BDC0 (read at its caller 0x1407E1590). */
    int32_t FindEffectIndex(const char* Name) const noexcept;

    /** @brief And the name of a number; null for none. 0x14081B5E0 (read). */
    const char* GetEffectName(int32_t Index) const noexcept;

    /** @brief Null for a number that is not in the file. */
    const EffectRecord* GetEffect(int32_t Index) const noexcept { return m_Effects.Get(Index); }
    const EmitterRecord* GetEmitter(int32_t Index) const noexcept { return m_Emitters.Get(Index); }
    const ParticleRecord* GetParticle(int32_t Index) const noexcept { return m_Particles.Get(Index); }
    const CurveRecord* GetCurve(int32_t Index) const noexcept { return m_Curves.Get(Index); }
    const ColorRecord* GetColors(int32_t Index) const noexcept { return m_Colors.Get(Index); }

    /** @brief The name of a texture of the same PACK, without its ending; null for none. */
    const char* GetTextureName(int32_t Index) const noexcept;

    uint32_t GetEffectCount(void) const noexcept { return m_Effects.m_Count; }
    uint32_t GetTextureCount(void) const noexcept { return m_Textures.m_Count; }

    /** @brief A player without an animation for a number that is not in the file. */
    effect_lib::CEmtPlayer GetAnimation(int32_t Index, uint32_t Node = 0) const noexcept;
    uint32_t GetAnimationNodeCount(int32_t Index) const noexcept;

private:
    template <typename Record>
    struct Table
    {
        const Record* m_Records = nullptr;
        uint32_t m_Count = 0;

        const Record* Get(int32_t Index) const noexcept
        {
            return Index >= 0 && static_cast<uint32_t>(Index) < m_Count ? m_Records + Index : nullptr;
        }
    };

    struct NameRecord
    {
        char m_Text[ParticleRecord::kNameSize];
    };

    struct TextureNameRecord
    {
        static constexpr uint32_t kSize = 64;

        char m_Text[kSize];
    };

    template <typename Record>
    Table<Record> FindTable(const uint8_t* Part) const noexcept;

    /** @brief The tables of names have no head but their number. */
    template <typename Record>
    Table<Record> FindNames(const uint8_t* Part) const noexcept;

    Table<EffectRecord> m_Effects;
    Table<EmitterRecord> m_Emitters;
    Table<ParticleRecord> m_Particles;
    Table<CurveRecord> m_Curves;
    Table<ColorRecord> m_Colors;
    Table<TextureNameRecord> m_Textures;
    Table<NameRecord> m_Names; // of the effects, in their order
    res::Kpk m_Animations;
};

} // namespace tp::eft
