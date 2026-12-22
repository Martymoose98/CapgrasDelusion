#include "game/ResLevel.h"

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/xon/Bxon.h"

using capgras::ByteRange;

size_t GetRecordSize(LevelRecordType Type) noexcept
{
    switch (Type)
    {
    case LevelRecordType::RectangleLight:
        return sizeof(LevelRectangleLight);

    case LevelRecordType::StaticMesh:
        return sizeof(LevelStaticMesh);

    case LevelRecordType::PointLight:
        return sizeof(LevelPointLight);

    case LevelRecordType::SpotLight:
        return sizeof(LevelSpotLight);

    case LevelRecordType::Effect:
        return sizeof(LevelEffect);

    case LevelRecordType::Sound:
        return sizeof(LevelSound);

    case LevelRecordType::ClipBoxes:
        return sizeof(LevelClipBoxes);

    case LevelRecordType::LocalSkyLight:
        return sizeof(LevelLocalSkyLight);

    case LevelRecordType::Gimmick:
        return sizeof(LevelGimmick);

    case LevelRecordType::EmtGimmick:
        return sizeof(LevelEmtGimmick);

    case LevelRecordType::GrayBoxCube:
    case LevelRecordType::GrayBoxCylinder:
    case LevelRecordType::GrayBoxStair:
        return sizeof(LevelGrayBox);

    case LevelRecordType::LadderEnd:
        return sizeof(LevelLadderEnd);

    case LevelRecordType::EventBox:
        return sizeof(LevelEventBox);

    case LevelRecordType::EventCylinder:
        return sizeof(LevelEventCylinder);

    case LevelRecordType::EnvironmentArea:
        return sizeof(LevelEnvironmentArea);

    case LevelRecordType::Character:
        return sizeof(LevelCharacter);

    case LevelRecordType::Object:
        return sizeof(LevelObject);

    case LevelRecordType::ActorPointLight:
        return sizeof(LevelActorPointLight);

    case LevelRecordType::ActorSpotLight:
        return sizeof(LevelActorSpotLight);
    }

    return 0;
}

const char* GetRecordName(const LevelRecord& Record) noexcept
{
    switch (Record.m_Type)
    {
    case LevelRecordType::StaticMesh:
        return static_cast<const LevelStaticMesh&>(Record).m_PackName.m_Text.Get();

    case LevelRecordType::LocalSkyLight:
        return static_cast<const LevelLocalSkyLight&>(Record).m_PackName.m_Text.Get();

    case LevelRecordType::Gimmick:
        return static_cast<const LevelGimmick&>(Record).m_Name.m_Text.Get();

    case LevelRecordType::EmtGimmick:
        return static_cast<const LevelEmtGimmick&>(Record).m_Name.m_Text.Get();

    case LevelRecordType::GrayBoxCube:
    case LevelRecordType::GrayBoxCylinder:
    case LevelRecordType::GrayBoxStair:
        return static_cast<const LevelGrayBox&>(Record).m_Name.m_Text.Get();

    case LevelRecordType::Character:
        return static_cast<const LevelCharacter&>(Record).m_Name.m_Text.Get();

    case LevelRecordType::Object:
        return static_cast<const LevelObject&>(Record).m_Name.m_Text.Get();

    case LevelRecordType::ActorPointLight:
        return static_cast<const LevelActorPointLight&>(Record).m_Name.Get();

    case LevelRecordType::ActorSpotLight:
        return static_cast<const LevelActorSpotLight&>(Record).m_Name.Get();

    default:
        return nullptr;
    }
}

static bool IsIntact(const ByteRange& Bytes, const LevelRecord* Record) noexcept
{
    if (!Bytes.Contains(Record, sizeof(LevelRecord)))
    {
        return false;
    }

    const size_t Size = GetRecordSize(Record->m_Type);

    if (!Bytes.Contains(Record, Size != 0 ? Size : sizeof(LevelRecord)))
    {
        return false;
    }

    if (Record->m_Type == LevelRecordType::ClipBoxes)
    {
        const auto& Clip = static_cast<const LevelClipBoxes&>(*Record);

        return Clip.m_BoxCount <= LevelClipBoxes::kMaxBoxes && Bytes.ContainsArray(Clip.m_Boxes.Get(), Clip.m_BoxCount);
    }

    const char* Name = GetRecordName(*Record);

    return Name == nullptr ? Record->m_Type != LevelRecordType::StaticMesh : Bytes.ContainsText(Name);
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
