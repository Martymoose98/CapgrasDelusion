#include "libtp/gx/MaterialInstance.h"

#include <algorithm>
#include <span>

namespace tp::gx
{

const tpGxMaterialInstanceV2::Texture* tpGxMaterialInstanceV2::FindTexture(const char* Register) const noexcept
{
    const uint32_t Hash = fnd::HashText(Register);

    for (const Texture& Entry : std::span(m_Textures.Get(), m_TextureCount))
    {
        if (Entry.m_Register.m_Hash == Hash)
        {
            return &Entry;
        }
    }

    return nullptr;
}

const float* tpGxMaterialInstanceV2::FindParameter(const char* Name) const noexcept
{
    const uint32_t Hash = fnd::HashText(Name);

    for (const ConstantBuffer& Buffer : std::span(m_ConstantBuffers.Get(), m_ConstantBufferCount))
    {
        for (const Parameter& Entry : std::span(Buffer.m_Parameters.Get(), Buffer.m_ParameterCount))
        {
            if (Entry.m_Name.m_Hash == Hash)
            {
                return Entry.m_Value;
            }
        }
    }

    return nullptr;
}

bool tpGxMaterialInstanceV2::IsIntact(const capgras::ByteRange& Bytes) const noexcept
{
    if (!Bytes.ContainsText(m_Master.m_Text.Get()) || !Bytes.ContainsArray(m_ConstantBuffers.Get(), m_ConstantBufferCount) ||
        !Bytes.ContainsArray(m_Textures.Get(), m_TextureCount) || !Bytes.ContainsArray(m_Variants.Get(), m_VariantCount))
    {
        return false;
    }

    const std::span Buffers(m_ConstantBuffers.Get(), m_ConstantBufferCount);
    const std::span Textures(m_Textures.Get(), m_TextureCount);

    const auto IsBufferInside = [&Bytes](const ConstantBuffer& Buffer)
    { return Bytes.ContainsArray(Buffer.m_Parameters.Get(), Buffer.m_ParameterCount); };
    const auto IsTextureInside = [&Bytes](const Texture& Entry)
    { return Bytes.ContainsText(Entry.m_Register.m_Text.Get()) && Bytes.ContainsText(Entry.m_File.m_Text.Get()); };

    return std::all_of(Buffers.begin(), Buffers.end(), IsBufferInside) && std::all_of(Textures.begin(), Textures.end(), IsTextureInside);
}

} // namespace tp::gx
