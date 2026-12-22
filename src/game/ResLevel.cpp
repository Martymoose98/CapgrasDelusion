#include "game/ResLevel.h"

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/xon/Bxon.h"

using capgras::ByteRange;

static size_t GetRecordSize(LevelRecordType Type) noexcept
{
    switch (Type)
    {
    case LevelRecordType::StaticMesh:
        return sizeof(LevelStaticMesh);

    case LevelRecordType::PointLight:
        return sizeof(LevelPointLight);

    case LevelRecordType::SpotLight:
        return sizeof(LevelSpotLight);
    }

    return sizeof(LevelRecord);
}

static bool IsIntact(const ByteRange& Bytes, const LevelRecord* Record) noexcept
{
    if (!Bytes.Contains(Record, sizeof(LevelRecord)) || !Bytes.Contains(Record, GetRecordSize(Record->m_Type)))
    {
        return false;
    }

    return Record->m_Type != LevelRecordType::StaticMesh ||
           Bytes.ContainsText(static_cast<const LevelStaticMesh*>(Record)->m_PackName.Get());
}

/** @brief Whether everything the three tables name lies inside the document. Ours: retail trusts it. */
static bool IsIntact(const ByteRange& Bytes, const LevelData& Level) noexcept
{
    const LevelData::Layer* Layers = Level.m_Layers.Get();

    if (!Bytes.ContainsArray(Layers, Level.m_LayerCount))
    {
        return false;
    }

    for (uint32_t LayerIndex = 0; LayerIndex < Level.m_LayerCount; ++LayerIndex)
    {
        const LevelData::Group* Groups = Layers[LayerIndex].m_Groups.Get();

        if (!Bytes.ContainsArray(Groups, Layers[LayerIndex].m_GroupCount))
        {
            return false;
        }

        for (uint32_t GroupIndex = 0; GroupIndex < Layers[LayerIndex].m_GroupCount; ++GroupIndex)
        {
            const auto* Records = Groups[GroupIndex].m_Records.Get();

            if (!Bytes.ContainsArray(Records, Groups[GroupIndex].m_RecordCount))
            {
                return false;
            }

            for (uint32_t Index = 0; Index < Groups[GroupIndex].m_RecordCount; ++Index)
            {
                if (!IsIntact(Bytes, Records[Index].Get()))
                {
                    return false;
                }
            }
        }
    }

    return true;
}

void ResLevel::Init(void)
{
    const ByteRange Bytes(GetHeader().data(), GetHeader().size());

    if (!tp::xon::IsBxon(Bytes, GetHeader().data(), sizeof(LevelData)))
    {
        capgras::Log("%s is not a level", GetName());
        return;
    }

    const LevelData* Level = reinterpret_cast<const tp::xon::BxonHeader*>(GetHeader().data())->GetPayload<LevelData>();

    if (Level == nullptr || !IsIntact(Bytes, *Level))
    {
        capgras::Log("%s is a damaged level", GetName());
        return;
    }

    m_pLevel = Level;
}
