#include "game/PhysicalChainTables.h"

#include <cstring>

#include "game/ResKpk.h"
#include "libtp/res/CtfTable.h"

using tp::res::Kpk;

static constexpr uint32_t kTableVersion = 102;
static constexpr int32_t kTableCount = 3;

static bool IsWhole(const char (&Name)[kChainNameSize]) noexcept { return memchr(Name, '\0', kChainNameSize) != nullptr; }

static bool IsIntact(const GroundFootRecord& Record) noexcept { return IsWhole(Record.m_Motion); }
static bool IsIntact(const ChainRecord& Record) noexcept { return IsWhole(Record.m_FirstJoint) && Record.m_JointCount > 0; }
static bool IsIntact(const ChainShapeRecord& Record) noexcept { return IsWhole(Record.m_Joint) && IsWhole(Record.m_OtherJoint); }

template <typename Record>
static std::span<const Record> ReadTable(const Kpk& Tables, int32_t Part) noexcept
{
    const std::span<const Record> Records = tp::res::GetCtfRecords<Record>(Tables.GetBytes(Part), '\0', kTableVersion);

    for (const Record& Next : Records)
    {
        if (!IsIntact(Next))
        {
            return {};
        }
    }

    return Records;
}

static Kpk FindTables(const Kpk& Model) noexcept { return Kpk(Kpk(Model.GetBytes(MdvlPart_Motion)).GetBytes(MdvlMotionPart_Tables)); }

PhysicalChainTables PhysicalChainTables::Read(const Kpk& Model) noexcept
{
    const Kpk Tables = FindTables(Model);

    return { ReadTable<GroundFootRecord>(Tables, MdvlTable_GroundFeet), ReadTable<ChainRecord>(Tables, MdvlTable_Chains),
             ReadTable<ChainShapeRecord>(Tables, MdvlTable_ChainShapes) };
}

int32_t PhysicalChainTables::CountDamaged(const Kpk& Model) noexcept
{
    const Kpk Tables = FindTables(Model);
    const PhysicalChainTables Read = PhysicalChainTables::Read(Model);
    const bool AreRead[kTableCount] = { !Read.m_GroundFeet.empty(), !Read.m_Chains.empty(), !Read.m_Shapes.empty() };
    int32_t Damaged = 0;

    for (int32_t Part = 0; Part < kTableCount; ++Part)
    {
        Damaged += !AreRead[Part] && !Tables.GetBytes(Part).empty() ? 1 : 0;
    }

    return Damaged;
}
