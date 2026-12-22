#pragma once

namespace tp::gx
{

/**
 * @brief What the owner of a mesh wants to do with it while it is drawn. Each is a switch of the shaders of all its materials, which costs
 * a little, and has numbers of its own among the materials' (SceneMesh::SetMaterialValue). A material whose shaders do not know a switch
 * goes without. 0x140046390 (read) takes such a record; the numbers behind the fields are the places in it.
 */
struct MeshSwitches
{
    bool m_bDithers = false;   // +0x3, TPSVAR_ENABLE_DITHER: leaves out more and more of its pixels, gAppDitherAlpha
    bool m_bDissolves = false; // +0x4, TPSVAR_ENABLE_ALPHA_DISSOLVE: vanishes along a noise of its materials, gAppAlpha
    bool m_bHasRimLight = false;  // +0x7, TPSVAR_ENABLE_RIM_EMISSIVE: its edges light up, gAppRimColor
    bool m_bHasOwnWorlds = false; // +0xB, TPSVAR_ENABLE_WORLD_OVERRIDE: eyeballs that turn, gAppWorldRow0 to 2 and gApp1WorldRow0 to 2
};

} // namespace tp::gx
