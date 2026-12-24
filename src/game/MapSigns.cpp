#include "game/MapSigns.h"

#include <algorithm>
#include <array>

#include "game/ActorMan.h"
#include "game/CActorHumanNpc.h"
#include "game/FlagPoints.h"
#include "game/GameProgress.h"
#include "game/QuestTable.h"

namespace map_signs
{

static bool IsOn(int32_t Flag) { return GameProgress::GetInstance().IsFlagOn(GameProgress::Set::Game, Flag); }
static bool IsSnowOn(int32_t Flag) { return GameProgress::GetInstance().IsFlagOn(GameProgress::Set::Snow, Flag); }
static bool IsKaineStory(void) { return GameProgress::GetInstance().GetData().m_bIsKaineStory == 1; }

// Maps, by AreaMap's numbers.
static constexpr int32_t kStoneFieldFar = 6;
static constexpr int32_t kStoneFieldNear = 7;
static constexpr int32_t kStoneFieldLate = 8;
static constexpr int32_t kFirstFloor = 9;
static constexpr int32_t kLastFloor = 11;
static constexpr int32_t kStoneFieldBehind = 12;
static constexpr int32_t kRobotLower = 21;
static constexpr int32_t kCliffVillage = 29;
static constexpr int32_t kForestField = 30;
static constexpr int32_t kNorthField = 37;

// ---- Signs -----------------------------------------------------------------------------------------------------------------------

int32_t GetPicture(Shop Kind) noexcept
{
    static constexpr std::array<int32_t, kShops> kPictures = { 2, 4, 5, 3, 1, 6, 7, 8 };

    return kPictures[static_cast<size_t>(Kind)];
}

Shops FindShops(void)
{
    Shops Found;

    for (const auto& pActor : ActorMan::GetInstance().GetActors())
    {
        const auto* const pPerson = pActor->IsActive() ? dynamic_cast<const CActorHumanNpc*>(pActor.get()) : nullptr;

        if (pPerson != nullptr && pPerson->GetShop())
        {
            Found.set(static_cast<size_t>(*pPerson->GetShop()));
        }
    }

    return Found;
}

bool HasPort(void)
{
    static constexpr int32_t kPortsFlag = 685;

    return IsOn(kPortsFlag) && FlagPoints::GetInstance().HasPlaceHere(FlagPoint::kPort);
}

bool HasWell(size_t Index)
{
    static constexpr int32_t kWellsFlag = 397;
    static constexpr int32_t kFirstWellFlag = 398;

    return IsOn(kWellsFlag) && IsOn(kFirstWellFlag + static_cast<int32_t>(Index));
}

bool HasSavePoint(int32_t Map)
{
    static constexpr int32_t kClosedFlag = 526; // of the new version's
    static constexpr int32_t kOpenFlag = 524;

    if (IsKaineStory() && (Map == kCliffVillage || (Map == kForestField && (!IsSnowOn(kClosedFlag) || IsSnowOn(kOpenFlag)))))
    {
        return true;
    }

    return FlagPoints::GetInstance().HasPlaceHere(FlagPoint::kSavePoint);
}

/** @brief Either of two flags. In 0x140440790 (read). */
static bool IsHouseOpen(void)
{
    static constexpr int32_t kFirstTimeFlag = 556;
    static constexpr int32_t kSecondTimeFlag = 918;

    return IsOn(kFirstTimeFlag) || IsOn(kSecondTimeFlag);
}

bool HasSavePointInBook(int32_t Map)
{
    return FlagPoints::GetInstance().HasPlaceHere(FlagPoint::kSavePoint) && !(IsHouseOpen() && Map == kRobotLower);
}

int32_t GetClient(void)
{
    static constexpr int32_t kNobody = -1;

    const QuestRecord* const pQuest = QuestTable::GetInstance().Find(GameProgress::GetInstance().GetData().m_MediatedQuest);

    return pQuest != nullptr && pQuest->m_OfferFlag != kNobody ? pQuest->m_Client : kNobody;
}

// ---- Names -----------------------------------------------------------------------------------------------------------------------

static bool HasPorts(void)
{
    static constexpr int32_t kPortsFlag = 685;

    return IsOn(kPortsFlag);
}

static bool HasPortsOrIsKaine(void) { return HasPorts() || IsKaineStory(); }

static bool IsWayBehindOpen(void)
{
    static constexpr int32_t kOpenFlag = 840;

    return IsOn(kOpenFlag);
}

static bool IsWayInForestOpen(void)
{
    static constexpr int32_t kOpenFlag = 524; // of the new version's

    return IsSnowOn(kOpenFlag);
}

enum Side : int32_t
{
    Side_Middle,
    Side_Left,
    Side_Right,
};

/** @brief A name that is not there from the beginning, or not the same. */
struct NameChange
{
    int32_t m_Map;
    bool m_bIsInBook;
    Side m_Side;
    size_t m_Index;
    bool (*m_pHasHappened)(void);
    int32_t m_After;
    int32_t m_Way; // the number of the way that is not there before, and then there is no name either; 0 for none
};

static constexpr NameChange kChanges[] = {
    { kStoneFieldFar, false, Side_Right, 1, &HasPorts, 1403700, 0 },
    { kStoneFieldLate, false, Side_Right, 1, &HasPorts, 1403700, 0 },
    { kStoneFieldNear, false, Side_Right, 1, &HasPorts, 6423400, 0 },
    { kFirstFloor, false, Side_Right, 0, &IsHouseOpen, 6420700, 2 },
    { kFirstFloor + 1, false, Side_Right, 0, &IsHouseOpen, 6420700, 2 },
    { kLastFloor, false, Side_Right, 0, &IsHouseOpen, 6420700, 2 },
    { kStoneFieldBehind, false, Side_Middle, 1, &IsWayBehindOpen, 6423200, 1 },
    { kForestField, false, Side_Left, 1, &IsWayInForestOpen, 6423200, 2 },
    { kNorthField, false, Side_Left, 0, &HasPortsOrIsKaine, 1403800, 0 },
    { kNorthField, false, Side_Left, 1, &IsKaineStory, 30031000, 0 },
    { kStoneFieldFar, true, Side_Right, 0, &HasPorts, 1403700, 0 },
    { kStoneFieldLate, true, Side_Right, 0, &HasPorts, 1403700, 0 },
    { kStoneFieldBehind, true, Side_Middle, 1, &IsWayBehindOpen, 6423200, 2 },
    { kNorthField, true, Side_Left, 0, &HasPorts, 30034300, 0 },
};

AreaMap::Names GetNames(const AreaMap& Map, int32_t Number, bool IsInBook, int32_t Side)
{
    AreaMap::Names Texts = Side == Side_Middle ? Map.m_CentreNames : Side == Side_Left ? Map.m_LeftNames : Map.m_RightNames;

    for (const NameChange& Change : kChanges)
    {
        if (Change.m_Map != Number || Change.m_bIsInBook != IsInBook || Change.m_Side != Side)
        {
            continue;
        }

        if (Change.m_pHasHappened())
        {
            Texts[Change.m_Index] = Change.m_After;
        }
        else if (Change.m_Way != 0)
        {
            Texts[Change.m_Index] = 0;
        }
    }

    return Texts;
}

bool IsWayKnown(int32_t Number, bool IsInBook, int32_t Way)
{
    return std::ranges::none_of(kChanges,
                                [&](const NameChange& Change)
                                {
                                    return Change.m_Map == Number && Change.m_bIsInBook == IsInBook && Change.m_Way == Way &&
                                           !Change.m_pHasHappened();
                                });
}

} // namespace map_signs
