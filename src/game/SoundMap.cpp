#include "game/SoundMap.h"

#include <cctype>
#include <cstdlib>

#include "capgras/Log.h"
#include "libtp/xon/ResXon.h"
#include "wwise/AkTypes.h"

namespace snow
{

/** @brief The payload of sound_param.bxon (measured): three lists of names, whose hashes are those of the events. */
struct SoundParam
{
    static constexpr uint32_t kTypeId = 0x5B51B010;

    struct Effect
    {
        tp::xon::hash_utf8_ptr m_Name;
        uint32_t m_Flags_maybe;
    };

    uint32_t m_MusicCount;
    tp::fnd::RelPtr<tp::xon::hash_utf8_ptr> m_Music;
    uint32_t m_EffectCount;
    tp::fnd::RelPtr<Effect> m_Effects;
    uint32_t m_VoiceCount;
    tp::fnd::RelPtr<tp::xon::hash_utf8_ptr> m_Voices;
};

static_assert(sizeof(SoundParam::Effect) == 12);

/** @brief The number behind the letters at the start of a name; false for a name without one. */
static bool ParseNumber(const char* Name, uint32_t& Number)
{
    static constexpr int32_t kDecimal = 10;

    while (*Name != '\0' && isdigit(static_cast<unsigned char>(*Name)) == 0)
    {
        ++Name;
    }

    Number = static_cast<uint32_t>(strtoul(Name, nullptr, kDecimal));

    return *Name != '\0';
}

bool SoundMap::Initialize(const tp::res::ResourcePack& Pack)
{
    const auto* File = dynamic_cast<const tp::xon::ResXon*>(Pack.Find(tp::fnd::HashTextPtr("sound_param.bxon")));
    const SoundParam* Param = File != nullptr ? File->GetPayload<SoundParam>() : nullptr;

    if (Param == nullptr)
    {
        capgras::Log("%s: no list of sounds", kPackName);
        return false;
    }

    const capgras::ByteRange Bytes(File->GetHeader().data(), File->GetHeader().size());

    const auto Add = [&Bytes](const tp::xon::hash_utf8_ptr& Name, Numbers& Target)
    {
        uint32_t Number = 0;

        if (Bytes.ContainsText(Name.m_Text.Get()) && ParseNumber(Name.m_Text.Get(), Number))
        {
            Target.emplace(Number, Name.m_Hash); // the first of a number counts
        }
    };

    if (!Bytes.ContainsArray(Param->m_Music.Get(), Param->m_MusicCount) ||
        !Bytes.ContainsArray(Param->m_Effects.Get(), Param->m_EffectCount) ||
        !Bytes.ContainsArray(Param->m_Voices.Get(), Param->m_VoiceCount))
    {
        return false;
    }

    for (uint32_t Index = 0; Index < Param->m_MusicCount; ++Index)
    {
        Add(Param->m_Music.Get()[Index], m_Music);
    }

    for (uint32_t Index = 0; Index < Param->m_EffectCount; ++Index)
    {
        Add(Param->m_Effects.Get()[Index].m_Name, m_Effects);
    }

    for (uint32_t Index = 0; Index < Param->m_VoiceCount; ++Index)
    {
        m_Voices.insert(Param->m_Voices.Get()[Index].m_Hash);
    }

    return true;
}

uint32_t SoundMap::FindVoice(const char* Name) const noexcept
{
    const uint32_t Hash = AkGetIdFromString(Name);

    return m_Voices.contains(Hash) ? Hash : 0;
}

uint32_t SoundMap::Find(const Numbers& Known, uint32_t Number)
{
    const auto Found = Known.find(Number);

    return Found != Known.end() ? Found->second : 0;
}

} // namespace snow
