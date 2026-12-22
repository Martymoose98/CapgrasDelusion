#include "libtp/eft/ResEfd.h"

#include <cstring>

#include "capgras/Log.h"

namespace tp::eft
{

static constexpr char kTableMagic[4] = { 'C', 'T', 'F', 'd' };

/** @brief The parts of an .efd (docs/formats/effects.md). */
enum EfdPart : int32_t
{
    EfdPart_Effects = 0,
    EfdPart_Emitters = 1,
    EfdPart_Particles = 2,
    EfdPart_Curves = 3,
    EfdPart_Colors = 4,
    EfdPart_Textures = 5,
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

template <typename Record>
ResEfd::Table<Record> ResEfd::FindNames(const uint8_t* Part) const noexcept
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());
    const auto* Count = reinterpret_cast<const uint32_t*>(Part);

    if (!Bytes.Contains(Count, sizeof(uint32_t)))
    {
        return {};
    }

    const auto* Records = reinterpret_cast<const Record*>(Count + 1);

    return Bytes.ContainsArray(Records, *Count) ? Table<Record>{ Records, *Count } : Table<Record>();
}

void ResEfd::Init(void)
{
    const res::Kpk File(GetHeader());

    m_Effects = FindTable<EffectRecord>(File.GetPart(EfdPart_Effects));
    m_Emitters = FindTable<EmitterRecord>(File.GetPart(EfdPart_Emitters));
    m_Particles = FindTable<ParticleRecord>(File.GetPart(EfdPart_Particles));
    m_Animations = res::Kpk(File.GetBytes(EfdPart_Animations));

    m_Curves = FindTable<CurveRecord>(File.GetPart(EfdPart_Curves));
    m_Colors = FindTable<ColorRecord>(File.GetPart(EfdPart_Colors));
    m_Textures = FindNames<TextureNameRecord>(File.GetPart(EfdPart_Textures));
    m_Names = FindNames<NameRecord>(File.GetPart(EfdPart_Names));

    if (m_Effects.m_Count == 0 || m_Names.m_Count != m_Effects.m_Count)
    {
        capgras::Log("%s is a damaged effect file", GetName());
    }
}

const EffectRecord* ResEfd::FindEffect(const char* Name) const noexcept
{
    return GetEffect(FindEffectIndex(Name));
}

int32_t ResEfd::FindEffectIndex(const char* Name) const noexcept
{
    for (uint32_t Index = 0; Index < m_Names.m_Count; ++Index)
    {
        if (strncmp(m_Names.m_Records[Index].m_Text, Name, sizeof(NameRecord)) == 0)
        {
            return static_cast<int32_t>(Index);
        }
    }

    return -1;
}

const char* ResEfd::GetEffectName(int32_t Index) const noexcept
{
    const NameRecord* const pRecord = m_Names.Get(Index);

    return pRecord != nullptr && memchr(pRecord->m_Text, '\0', sizeof(pRecord->m_Text)) != nullptr ? pRecord->m_Text : nullptr;
}

const char* ResEfd::GetTextureName(int32_t Index) const noexcept
{
    const TextureNameRecord* Record = m_Textures.Get(Index);

    return Record != nullptr && memchr(Record->m_Text, '\0', sizeof(Record->m_Text)) != nullptr ? Record->m_Text : nullptr;
}

effect_lib::CEmtPlayer ResEfd::GetAnimation(int32_t Index, uint32_t Node) const noexcept
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

    return effect_lib::CEmtPlayer(Bytes, reinterpret_cast<const effect_lib::EmtHeader*>(m_Animations.GetPart(Index)), Node);
}

uint32_t ResEfd::GetAnimationNodeCount(int32_t Index) const noexcept
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

    return effect_lib::CEmtPlayer::GetNodeCount(Bytes, reinterpret_cast<const effect_lib::EmtHeader*>(m_Animations.GetPart(Index)));
}

} // namespace tp::eft
