#pragma once

namespace tp::gx
{

/** @brief Whether a part of a mesh is seen, and whether it casts a shadow. */
struct PartVisibility
{
    bool m_bShown = true;
    bool m_bCastsShadow = true;
};

} // namespace tp::gx
