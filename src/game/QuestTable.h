#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "libtp/fnd/RelPtr.h"
#include "libtp/res/ResourcePack.h"

/** @brief A part of a quest: it goes on when its flag does. 32 bytes in the file. */
struct QuestStep
{
    static constexpr int32_t kNoText = -9999;
    static constexpr int16_t kNoItem = -9999;
    static constexpr size_t kItems = 4;

    int32_t m_Flag;
    int32_t m_Text; // what the player has heard, or kNoText
    int32_t m_Unknown_08[3];
    int16_t m_Items[kItems]; // +0x14: what is wanted, up to the first that is none
    int8_t m_ItemCounts[kItems];
};

static_assert(sizeof(QuestStep) == 32);

/** @brief A quest. 52 bytes in the file; what is not named was not read. */
struct QuestRecord
{
    int32_t m_IsThere;   // 1, or -1 where there is none
    int32_t m_TitleText; // in nier_text.txd
    int32_t m_Client;       // +0x08, the number of who gives it
    int32_t m_ClientText;   // +0x0C: what one is told about it before one takes it
    int32_t m_ClientMap;        // +0x10: where the client is, by AreaMap's numbers,
    int32_t m_ClientOnMap[2];   // +0x14: there,
    int32_t m_ClientInWorld[2]; // +0x1C: and on the map of the world
    int32_t m_OfferFlag;    // +0x24: with it there is somebody who gives it
    int32_t m_LostFlag;     // +0x28: with it nobody can go on any more
    int32_t m_StepCount;    // +0x2C: with fewer than two it counts as none
    uint32_t m_StepsOffset; // +0x30, from the head of the file
};

static_assert(sizeof(QuestRecord) == 52);

/** @brief A thing that somebody wants. */
struct QuestNeed
{
    int32_t m_Item;
    int32_t m_Count;
};

/** @brief A step of a quest that the new version has added: snow_sub_quest_param.bxon. */
struct SnowQuestStep
{
    int32_t m_Text;
    int32_t m_Flag;
    uint8_t m_bIsSnowFlag; // of the new version's own flags
    uint8_t m_Filler[3];
    int32_t m_NeedCount;
    tp::fnd::RelPtr<QuestNeed> m_Needs;
};

static_assert(sizeof(SnowQuestStep) == 20);

/** @brief What stands there in the place of the steps in the older file. */
struct SnowQuest
{
    int32_t m_Number;
    int32_t m_Unknown_04[2];
    int32_t m_LostFlag;
    uint8_t m_bIsLostFlagSnow;
    uint8_t m_Filler[3];
    int32_t m_StepCount;
    tp::fnd::RelPtr<SnowQuestStep> m_Steps;
};

static_assert(sizeof(SnowQuest) == 28);

/** @brief The payload of snow_sub_quest_param.bxon in param/xon/sub_quest_param. Read in 0x1403BA7C0. */
struct SnowQuestPackage
{
    static constexpr uint32_t kTypeId = 0xBEAAD6B6;

    int32_t m_Count;
    tp::fnd::RelPtr<SnowQuest> m_Quests;
};

/** @brief All quests, by number. Retail's object is at 0x144374A00; it has no type information, and the name is ours. */
class QuestTable
{
public:
    static constexpr const char* kPackName = "snow/struct2bin/nier_quest_qstl";
    static constexpr const char* kSnowPackName = "param/xon/sub_quest_param";

    /** @brief From this number on the steps are in the new version's own file. In 0x1403BA270 and its neighbours (read). */
    static constexpr int32_t kFirstSnowQuest = 82;

    /** @brief How far the player has come. The order is that of the book's icons (0x1404FE430, read). */
    enum class State : int32_t
    {
        Running = 0,
        NotBegun = 1,
        Done = 2,
        Lost = 3, // nobody can finish it any more
    };

    static QuestTable& GetInstance(void);

    /** @brief The PACK must stay. */
    bool Load(const tp::res::ResourcePack& Pack);

    /** @brief The same from the file itself, which must stay. */
    bool Load(std::span<const uint8_t> File);

    /** @brief The PACK must stay. In 0x1403BB3B0 (read). */
    bool LoadSnowQuests(const tp::res::ResourcePack& Pack);
    void Clear(void) noexcept;

    /** @brief Null for a number that is none. 0x1403BA400 (read). */
    const QuestRecord* Find(int32_t Number) const noexcept;

    /** @brief One more than the highest number. */
    int32_t GetEnd(void) const noexcept { return static_cast<int32_t>(m_Records.size()); }

    /** @brief 0x1403BAF50, 0x1403BABF0, 0x1403BAE00 and those that ask them (read). */
    State GetState(int32_t Number) const noexcept;

    /** @brief One step, of whichever file it is. */
    struct Step
    {
        int32_t m_Flag = -1;
        bool m_bIsSnowFlag = false;
        int32_t m_Text = QuestStep::kNoText;
        std::vector<QuestNeed> m_Needs;

        bool IsDone(void) const noexcept;
    };

    /** @brief 0x1403BA470, 0x1403BA510, 0x1403BAA50 and 0x1403BA7C0 (read). Empty for a number that is none. */
    std::vector<Step> GetSteps(int32_t Number) const;

    /** @brief The last step whose flag is on, or none. 0x1403BA270 (read). */
    static std::optional<size_t> FindLastStep(std::span<const Step> Steps) noexcept;

    /** @brief Whether somebody has it to give, and the player is not sent to them already. 0x1403BAB00 (read). */
    bool IsOffered(int32_t Number) const;
    int32_t CountOffered(void) const;

    /** @brief The player has begun it: the flag of its first step. _NoticeBeginQuest, 0x1403BB200 (read). False if there is no such quest. */
    bool Begin(int32_t Number) const;

    /** @brief How many of all quests are done, in percent. In 0x140521FA0 with 0x1403BA150 (read). */
    int32_t GetDoneShare(void) const noexcept;

private:
    QuestTable(void) = default;

    const SnowQuest* FindSnowQuest(int32_t Number) const noexcept;

    std::span<const uint8_t> m_File;
    std::span<const QuestRecord> m_Records;
    std::span<const SnowQuest> m_SnowQuests;
};
