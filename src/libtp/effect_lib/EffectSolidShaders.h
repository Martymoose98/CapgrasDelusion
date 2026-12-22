#pragma once

namespace tp::effect_lib
{

/**
 * @brief The shaders 14 to 19, which write a surface into the G-buffer: part of the source that EffectShaders.cpp compiles. They use its
 * constants and its functions.
 */
const char* GetSolidShaderSource(void) noexcept;

} // namespace tp::effect_lib
