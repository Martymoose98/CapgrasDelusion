#pragma once

#include "libtp/effect_lib/CEffectPartsBase.h"

namespace tp::effect_lib
{

/** @brief Particles that are two sprites across each other, standing in space. Class name from RTTI (vtable 0x140CE6838). */
class CEffectCrossParts final : public CEffectPartsBase
{
public:
    using CEffectPartsBase::CEffectPartsBase;

private:
    /** @brief 0x140802890 (read). Unlike a sprite, one without size or opacity is drawn too, and the pivot does not count. */
    void DrawParticles(const Vector4& EffectColor, const EffectRunKind& Kind, EffectDrawList& List) override;
};

} // namespace tp::effect_lib
