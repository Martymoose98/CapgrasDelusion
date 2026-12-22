#pragma once

#include "libtp/res/Resource.h"
#include "libtp/tanda/TandaParam.h"

namespace tp::tanda
{

/** @brief A .tanda file of a loaded PACK. Class name from RTTI (vtable 0x140CE56F8). */
class ResTanda final : public res::Resource
{
public:
    /** @brief Checks the document's type: 0x1407F2200 with 0x1408CBA90 (read). */
    void Init(void) override;
    void Release(void) override { m_pParam = nullptr; }

    /** @brief Null for a damaged file. */
    const tpTandaParam* GetParam(void) const noexcept { return m_pParam; }

    /** @brief By name; null when there is none. */
    const Composition* FindComposition(uint32_t NameHash) const noexcept;
    const Sprite* FindSprite(uint32_t NameHash) const noexcept;

private:
    const tpTandaParam* m_pParam = nullptr;
};

} // namespace tp::tanda
