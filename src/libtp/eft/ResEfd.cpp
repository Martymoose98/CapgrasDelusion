#include "libtp/eft/ResEfd.h"

#include <cstring>

#include "capgras/Log.h"

namespace tp::eft
{

static constexpr char kTableMagic[4] = { 'C', 'T', 'F', 'd' };

/** @brief The parts of an .efd (measured in the title's; what the others hold is in docs/title_scene.md). */
enum EfdPart : int32_t
{
    EfdPart_Effects = 0,
    EfdPart_Emitters = 1,
    EfdPart_Particles = 2,
    EfdPart_Animations = 6, // a KPK of its own
    EfdPart_Names = 7,
};

template <typename Record>
ResEfd::Table<Record> ResEfd::FindTable(const uint8_t* Part) const noexcept
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());
    const auto* Header = reinterpret_cast<const EffectTableHeader*>(Part);

    if (!Bytes.Contains(Header, sizeof(EffectTableHeader)) || memcmp(Header->m_Magic, kTableMagic, sizeof(kTableMagic)) != 0)
    {
        return {};
    }

    const auto* Records = reinterpret_cast<const Record*>(Header + 1);

    return Bytes.ContainsArray(Records, Header->m_Count) ? Table<Record>{ Records, Header->m_Count } : Table<Record>();
}

void ResEfd::Init(void)
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());
    const res::Kpk File(GetHeader());

    m_Effects = FindTable<EffectRecord>(File.GetPart(EfdPart_Effects));
    m_Emitters = FindTable<EmitterRecord>(File.GetPart(EfdPart_Emitters));
    m_Particles = FindTable<ParticleRecord>(File.GetPart(EfdPart_Particles));
    m_Animations = res::Kpk(File.GetBytes(EfdPart_Animations));

    // The names have no head but their number.
    const auto* NameCount = reinterpret_cast<const uint32_t*>(File.GetPart(EfdPart_Names));

    if (Bytes.Contains(NameCount, sizeof(uint32_t)) &&
        Bytes.ContainsArray(reinterpret_cast<const NameRecord*>(NameCount + 1), *NameCount))
    {
        m_Names = { reinterpret_cast<const NameRecord*>(NameCount + 1), *NameCount };
    }

    if (m_Effects.m_Count == 0 || m_Names.m_Count != m_Effects.m_Count)
    {
        capgras::Log("%s is a damaged effect file", GetName());
    }
}

const EffectRecord* ResEfd::FindEffect(const char* Name) const noexcept
{
    for (uint32_t Index = 0; Index < m_Names.m_Count; ++Index)
    {
        if (strncmp(m_Names.m_Records[Index].m_Text, Name, sizeof(NameRecord)) == 0)
        {
            return m_Effects.Get(static_cast<int32_t>(Index));
        }
    }

    return nullptr;
}

const EmitterRecord* ResEfd::GetEmitter(int32_t Index) const noexcept
{
    return m_Emitters.Get(Index);
}

const ParticleRecord* ResEfd::GetParticle(int32_t Index) const noexcept
{
    return m_Particles.Get(Index);
}

effect_lib::CEmtPlayer ResEfd::GetAnimation(int32_t Index) const noexcept
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

    return effect_lib::CEmtPlayer(Bytes, reinterpret_cast<const effect_lib::EmtHeader*>(m_Animations.GetPart(Index)));
}

} // namespace tp::eft
