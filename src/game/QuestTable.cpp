#include "game/QuestTable.h"

#include <algorithm>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "libtp/xon/ResXon.h"

/** @brief The head of the file, as far as it is needed. */
struct QuestFileHeader
{
    static constexpr uint32_t kMagic = 0x545351; // "QST"; the fourth byte tells in retail that the addresses are worked out
    static constexpr uint32_t kMagicMask = 0xFFFFFF;
    static constexpr int32_t kVersion = 20091006;

    uint32_t m_Magic;
    int32_t m_Version;
    uint32_t m_RecordsOffset;
    uint32_t m_Count;
};

static_assert(sizeof(QuestFileHeader) == 16);

static constexpr const char* kFileName = "nier_quest.qstl";
static constexpr const char* kSnowFileName = "snow_sub_quest_param.bxon";

QuestTable& QuestTable::GetInstance(void)
{
    static QuestTable s_Instance;

    return s_Instance;
}

void QuestTable::Clear(void) noexcept
{
    m_File = {};
    m_Records = {};
    m_SnowQuests = {};
}

bool QuestTable::Load(const tp::res::ResourcePack& Pack)
{
    const tp::res::Resource* const pFile = Pack.Find(tp::fnd::HashTextPtr(kFileName));

    if (pFile == nullptr)
    {
        capgras::Log("%s is not in its PACK", kFileName);
        return false;
    }

    return Load(pFile->GetHeader());
}

bool QuestTable::Load(std::span<const uint8_t> File)
{
    m_File = {};
    m_Records = {};

    const auto* const pHeader = reinterpret_cast<const QuestFileHeader*>(File.data());

    if (File.size() < sizeof(QuestFileHeader) || (pHeader->m_Magic & QuestFileHeader::kMagicMask) != QuestFileHeader::kMagic ||
        pHeader->m_Version != QuestFileHeader::kVersion)
    {
        capgras::Log("%s is of another kind or version", kFileName);
        return false;
    }

    const size_t Offset = std::min<size_t>(pHeader->m_RecordsOffset, File.size());
    const auto* const pRecords = reinterpret_cast<const QuestRecord*>(File.data() + Offset);

    if (!capgras::ByteRange(File.data(), File.size()).ContainsArray(pRecords, pHeader->m_Count))
    {
        capgras::Log("%s is cut off", kFileName);
        return false;
    }

    m_File = File;
    m_Records = { pRecords, pHeader->m_Count };

    return true;
}

/** @brief Whether every pointer in it leads to a place in the file. Ours: retail does not look. */
static bool IsWhole(const SnowQuestPackage& Package, const capgras::ByteRange& Bytes)
{
    if (Package.m_Count < 0 || !Bytes.ContainsArray(Package.m_Quests.Get(), static_cast<uint32_t>(Package.m_Count)))
    {
        return false;
    }

    const auto HasNeeds = [&Bytes](const SnowQuestStep& Step)
    { return Step.m_NeedCount >= 0 && Bytes.ContainsArray(Step.m_Needs.Get(), static_cast<uint32_t>(Step.m_NeedCount)); };

    const auto HasSteps = [&Bytes, &HasNeeds](const SnowQuest& Quest)
    {
        return Quest.m_StepCount >= 0 && Bytes.ContainsArray(Quest.m_Steps.Get(), static_cast<uint32_t>(Quest.m_StepCount)) &&
               std::all_of(Quest.m_Steps.Get(), Quest.m_Steps.Get() + Quest.m_StepCount, HasNeeds);
    };

    return std::all_of(Package.m_Quests.Get(), Package.m_Quests.Get() + Package.m_Count, HasSteps);
}

bool QuestTable::LoadSnowQuests(const tp::res::ResourcePack& Pack)
{
    m_SnowQuests = {};

    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(Pack.Find(tp::fnd::HashTextPtr(kSnowFileName)));
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<SnowQuestPackage>() : nullptr;

    if (pPackage == nullptr || !IsWhole(*pPackage, capgras::ByteRange(pFile->GetHeader().data(), pFile->GetHeader().size())))
    {
        capgras::Log("%s cannot be used", kSnowFileName);
        return false;
    }

    m_SnowQuests = { pPackage->m_Quests.Get(), static_cast<size_t>(pPackage->m_Count) };

    return true;
}

const QuestRecord* QuestTable::Find(int32_t Number) const noexcept
{
    static constexpr int32_t kNone = -1;
    static constexpr int32_t kFewestSteps = 2;

    if (Number < 0 || Number >= GetEnd())
    {
        return nullptr;
    }

    const QuestRecord& Record = m_Records[static_cast<size_t>(Number)];

    return Record.m_IsThere != kNone && Record.m_StepCount >= kFewestSteps ? &Record : nullptr;
}

const SnowQuest* QuestTable::FindSnowQuest(int32_t Number) const noexcept
{
    const auto Found = std::ranges::find(m_SnowQuests, Number, &SnowQuest::m_Number);

    return Found != m_SnowQuests.end() ? &*Found : nullptr;
}

/** @brief A number that is too high, or none, is never on. */
static bool IsOn(int32_t Flag, bool IsSnow) noexcept
{
    return GameProgress::GetInstance().IsFlagOn(IsSnow ? GameProgress::Set::Snow : GameProgress::Set::Game, Flag);
}

bool QuestTable::Step::IsDone(void) const noexcept { return IsOn(m_Flag, m_bIsSnowFlag); }

std::vector<QuestTable::Step> QuestTable::GetSteps(int32_t Number) const
{
    const QuestRecord* const pRecord = Find(Number);
    std::vector<Step> Steps;

    if (pRecord == nullptr)
    {
        return Steps;
    }

    if (Number >= kFirstSnowQuest)
    {
        const SnowQuest* const pQuest = FindSnowQuest(Number);

        for (int32_t Index = 0; pQuest != nullptr && Index < pQuest->m_StepCount; ++Index)
        {
            const SnowQuestStep& One = pQuest->m_Steps.Get()[Index];
            Steps.push_back({ One.m_Flag, One.m_bIsSnowFlag != 0, One.m_Text, { One.m_Needs.Get(), One.m_Needs.Get() + One.m_NeedCount } });
        }

        return Steps;
    }

    const auto* const pFirst = reinterpret_cast<const QuestStep*>(m_File.data() + std::min<size_t>(pRecord->m_StepsOffset, m_File.size()));

    if (!capgras::ByteRange(m_File.data(), m_File.size()).ContainsArray(pFirst, static_cast<uint32_t>(pRecord->m_StepCount)))
    {
        return Steps;
    }

    for (const QuestStep& One : std::span(pFirst, static_cast<size_t>(pRecord->m_StepCount)))
    {
        Step New = { One.m_Flag, false, One.m_Text, {} };

        for (size_t Index = 0; Index < QuestStep::kItems && One.m_Items[Index] != QuestStep::kNoItem; ++Index)
        {
            New.m_Needs.push_back({ One.m_Items[Index], One.m_ItemCounts[Index] });
        }

        Steps.push_back(std::move(New));
    }

    return Steps;
}

std::optional<size_t> QuestTable::FindLastStep(std::span<const Step> Steps) noexcept
{
    const auto Found = std::find_if(Steps.rbegin(), Steps.rend(), [](const Step& One) { return One.IsDone(); });

    return Found != Steps.rend() ? std::optional(static_cast<size_t>(Steps.rend() - Found) - 1) : std::nullopt;
}

QuestTable::State QuestTable::GetState(int32_t Number) const noexcept
{
    const QuestRecord* const pRecord = Find(Number);
    const std::vector<Step> Steps = GetSteps(Number);

    if (Steps.empty() || !Steps.front().IsDone())
    {
        return State::NotBegun;
    }

    if (Steps.back().IsDone())
    {
        return State::Done;
    }

    const SnowQuest* const pQuest = Number >= kFirstSnowQuest ? FindSnowQuest(Number) : nullptr;
    const bool IsLost = pQuest != nullptr ? IsOn(pQuest->m_LostFlag, pQuest->m_bIsLostFlagSnow != 0) : IsOn(pRecord->m_LostFlag, false);

    return IsLost ? State::Lost : State::Running;
}

bool QuestTable::IsOffered(int32_t Number) const
{
    static constexpr int32_t kLastFlag = 0x7FF;
    static constexpr int32_t kQuestOfOther = 47; // one that waits for another flag, too
    static constexpr int32_t kOtherFlag = 2023;

    const GameProgress& Progress = GameProgress::GetInstance();
    const QuestRecord* const pRecord = Find(Number);

    if (pRecord == nullptr || Number >= kFirstSnowQuest || Number == Progress.GetData().m_MediatedQuest || pRecord->m_OfferFlag < 0 ||
        pRecord->m_OfferFlag > kLastFlag)
    {
        return false;
    }

    return IsOn(pRecord->m_OfferFlag, false) && (Number != kQuestOfOther || IsOn(kOtherFlag, false)) && GetState(Number) == State::NotBegun;
}

int32_t QuestTable::CountOffered(void) const
{
    int32_t Count = 0;

    for (int32_t Number = 0; Number < GetEnd(); ++Number)
    {
        Count += IsOffered(Number) ? 1 : 0;
    }

    return Count;
}

bool QuestTable::Begin(int32_t Number) const
{
    const std::vector<Step> Steps = GetSteps(Number);

    if (Steps.empty())
    {
        return false;
    }

    const Step& First = Steps.front();
    GameProgress::GetInstance().SetFlag(First.m_bIsSnowFlag ? GameProgress::Set::Snow : GameProgress::Set::Game, First.m_Flag, true);

    return true;
}

int32_t QuestTable::GetDoneShare(void) const noexcept
{
    static constexpr int32_t kPercent = 100;

    int32_t All = 0;
    int32_t Done = 0;

    for (int32_t Number = 0; Number < GetEnd(); ++Number)
    {
        if (Find(Number) != nullptr)
        {
            ++All;
            Done += GetState(Number) == State::Done ? 1 : 0;
        }
    }

    return All > 0 ? kPercent * Done / All : 0;
}
