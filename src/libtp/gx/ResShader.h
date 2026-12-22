#pragma once

#include "libtp/res/Resource.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief A .shbin file of a loaded PACK: one of the game's own compiled shaders. Class name from RTTI. */
class ResShader final : public res::Resource
{
public:
    void Init(void) override {}
    void Release(void) override { m_Shader.Reset(); }

    /** @brief The shader, made at the first call; null for a damaged file. 0x1407F27E0 (read). */
    const rhi::RefPtr<rhi::Shader>& GetShader(void);

    /** @brief Direct3D's own part of the file; empty for a damaged one. In 0x1407A42B0 (read). */
    std::span<const uint8_t> GetBytecode(void) const noexcept;

private:
    rhi::RefPtr<rhi::Shader> m_Shader;
};

} // namespace tp::gx
