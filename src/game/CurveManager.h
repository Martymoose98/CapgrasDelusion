#pragma once

#include <cstdint>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KeyCurve.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{

/** @brief curve_param.bxon, by its name and sizes (measured): 18 curves, which the game counts by its enumeration GeneralCurveType. */
struct CurveParamPackage
{
    static constexpr uint32_t kTypeId = 0x7A9CE27C;

    struct Entry
    {
        uint32_t m_Unknown00[2]; // 0 in all
        tp::K_MATH::KeyCurve m_Curve;
    };

    int32_t m_Count;
    tp::fnd::RelPtr<Entry> m_Entries;
};

static_assert(sizeof(CurveParamPackage::Entry) == 20);

/** @brief Curves that all of the game shares. Class name from RTTI (vtable 0x140C953B0); the object is at 0x1443409C0. */
class CurveManager
{
public:
    static CurveManager& GetInstance(void);

    /** @brief 0x1406D3DD0 (inferred from its caller, which starts such managers). */
    void LoadFiles(void);
    void Finalize(void) noexcept { m_Files = {}; }

    /** @brief A value by the number of its curve; 0 for -1 (0x1406D3D90, read), and in ours for one that there is not. */
    float Get(int32_t Number, float Time) const noexcept;

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
};

} // namespace snow
