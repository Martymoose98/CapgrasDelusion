#pragma once

#include <memory>

#include "libtp/res/Kpk.h"
#include "libtp/res/Resource.h"

/**
 * @brief What the four classes below have in common: the file is a KPK, and nothing is done with it before somebody asks for a part. Ours;
 * in retail each of them stands alone and only keeps the file's address, at +0xC8 (0x140665E60, read).
 */
class ResKpk : public tp::res::Resource
{
public:
    void Init(void) override { m_File = tp::res::Kpk(GetHeader()); }
    void Release(void) override { m_File = {}; }

    const tp::res::Kpk& GetFile(void) const noexcept { return m_File; }

private:
    tp::res::Kpk m_File;
};

/** @brief The parts of an .mdvl, by what is in them (docs/formats/kpk.md). The names are ours. */
enum MdvlPart : int32_t
{
    MdvlPart_Model = 0,     // a KPK: the mesh, collision, numbered places
    MdvlPart_Motion = 1,    // a KPK: the skeleton, a KPK of motions, a KPK of tables
    MdvlPart_UvMotion = 2,  // a KPK; empty in all but six files
};

/** @brief The parts of an .mdvl's first part. */
enum MdvlModelPart : int32_t
{
    MdvlModelPart_Mesh = 0,          // a KPK: 'MESH', 'NODT', 'HEAP' and one without a mark
    MdvlModelPart_Collision = 1,     // a KPK of 'CGOL'
    MdvlModelPart_Parts = 2,         // 'CCF', see ModelParts
    MdvlModelPart_Combination_maybe = 3, // 'COMB'
};

/** @brief The parts of an .mdvl's second part. */
enum MdvlMotionPart : int32_t
{
    MdvlMotionPart_Skeleton = 0, // 'CJF'
    MdvlMotionPart_Motions = 1,  // a KPK of 'CMF'
    MdvlMotionPart_Tables = 2,   // a KPK of 'CTF'
};

/** @brief The parts of that KPK of tables, see PhysicalChainTables. */
enum MdvlTable : int32_t
{
    MdvlTable_GroundFeet = 0,
    MdvlTable_Chains = 1,
    MdvlTable_ChainShapes = 2,
};

/** @brief .mdvl: a model of the older engine, with its motions. Class name from RTTI (vtable 0x140C87080). */
class ResMDVL final : public ResKpk
{
public:
    static std::unique_ptr<tp::res::Resource> Create(void) { return std::make_unique<ResMDVL>(); }
};

/** @brief .cmpl: motions of the older engine, a 'CMF' a part. Class name from RTTI (vtable 0x140C86CF8). */
class ResCMPL final : public ResKpk
{
public:
    static std::unique_ptr<tp::res::Resource> Create(void) { return std::make_unique<ResCMPL>(); }
};

/** @brief .cgol: collision, up to six 'CGOL' by purpose. Class name from RTTI (vtable 0x140C86C18). */
class ResCGOL final : public ResKpk
{
public:
    static std::unique_ptr<tp::res::Resource> Create(void) { return std::make_unique<ResCGOL>(); }
};

/** @brief .pakl: a script and its tables, taken by number. Class name from RTTI (vtable 0x140C870F0). */
class ResPAKL final : public ResKpk
{
public:
    static std::unique_ptr<tp::res::Resource> Create(void) { return std::make_unique<ResPAKL>(); }
};
