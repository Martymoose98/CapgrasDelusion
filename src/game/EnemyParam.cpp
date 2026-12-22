#include "game/EnemyParam.h"

#include <algorithm>
#include <cstring>
#include <type_traits>

#include "game/GameDifficult.h"

/** @brief How a number grows with the level where the map does not give it. */
enum class Growth : uint8_t
{
    None,
    Steps,  // by the same factor for every level above the first
    Linear, // by a part of the level
};

static constexpr int32_t kBaseModelColumn = 0;
static constexpr int32_t kNumberColumn = 0;

static Growth GetGrowth(int32_t Column) noexcept
{
    switch (Column)
    {
    case 20:
    case 23:
    case 24:
        return Growth::Steps;
    case 21:
    case 22:
    case 25:
    case 26:
    case 27:
    case 28:
        return Growth::Linear;
    default:
        return Growth::None;
    }
}

static int32_t Grow(int32_t Value, int32_t Level, Growth How) noexcept
{
    static constexpr float kStep = 1.2457f; // 0x140BA775C
    static constexpr float kPart = 0.375f;  // 0x140BA7758

    if (How == Growth::None || Level <= 1)
    {
        return Value;
    }

    auto Result = static_cast<float>(Value);

    if (How == Growth::Linear)
    {
        return static_cast<int32_t>(static_cast<float>(Level) * kPart * Result + Result);
    }

    for (int32_t Step = 1; Step < Level; ++Step)
    {
        Result *= kStep;
    }

    return static_cast<int32_t>(Result);
}

static_assert(std::is_trivially_copyable_v<EnemyParam>); // its numbers lie one behind the other, as the columns do

/** @brief Retail does not mind capitals: 0x140424FB0 (read). */
static bool IsSameName(std::string_view Left, std::string_view Right) noexcept
{
    const auto ToLower = [](char Letter) { return Letter >= 'A' && Letter <= 'Z' ? static_cast<char>(Letter - 'A' + 'a') : Letter; };

    return std::ranges::equal(Left, Right, {}, ToLower, ToLower);
}

bool EnemyTables::FindBase(const ScriptTable& Common, std::string_view Model, EnemyParam& Base) noexcept
{
    const int32_t Sheet = Common.FindSheet(kBaseSheet);

    for (int32_t Row = 0; Row < Common.GetRowCount(Sheet); ++Row)
    {
        if (!IsSameName(Common.GetText(Sheet, Row, kBaseModelColumn), Model))
        {
            continue;
        }

        int32_t Values[sizeof(EnemyParam) / sizeof(int32_t)] = {};

        for (int32_t Index = 0; Index < EnemyParam::kColumnCount; ++Index)
        {
            Values[Index] = Common.GetInt(Sheet, Row, kBaseModelColumn + 1 + Index);
        }

        memcpy(&Base, Values, sizeof(Base));

        return true;
    }

    return false;
}

int32_t EnemyTables::FindRow(const ScriptTable& Map, int32_t Number) noexcept
{
    const int32_t Sheet = Map.FindSheet(kSheet);

    for (int32_t Row = 0; Row < Map.GetRowCount(Sheet); ++Row)
    {
        if (Map.GetInt(Sheet, Row, kNumberColumn) == Number)
        {
            return Row;
        }
    }

    return ScriptTable::kNotFound;
}

EnemyParam EnemyTables::Make(const EnemyParam& Base, const ScriptTable& Map, int32_t Row, const snow::DifficultParam& Difficulty,
                             bool IsLate) noexcept
{
    static constexpr int32_t kLevelIndex = offsetof(EnemyParam, m_Level) / sizeof(int32_t);

    const int32_t Sheet = Map.FindSheet(kSheet);
    int32_t Values[sizeof(EnemyParam) / sizeof(int32_t)];
    memcpy(Values, &Base, sizeof(Values));

    for (int32_t Index = 0; Index < EnemyParam::kColumnCount; ++Index)
    {
        const int32_t Column = EnemyParam::kFirstColumn + Index;

        // The level stands in front of all that grow with it.
        Values[Index] =
            Map.IsEmpty(Sheet, Row, Column) ? Grow(Values[Index], Values[kLevelIndex], GetGrowth(Column)) : Map.GetInt(Sheet, Row, Column);
    }

    EnemyParam Result;
    memcpy(&Result, Values, sizeof(Result));
    std::fill(std::begin(Result.m_Unknown90), std::end(Result.m_Unknown90), int64_t{ 0 });

    const snow::DifficultParam::Enemy& Rates = IsLate ? Difficulty.m_LateEnemy : Difficulty.m_Enemy;
    const auto Scale = [](int32_t& Value, float Rate) { Value = static_cast<int32_t>(static_cast<float>(Value) * Rate); };

    // What has a life of 1 is there to break at the first blow.
    if (Result.m_Life != 1)
    {
        Scale(Result.m_Life, Rates.m_Life);
    }

    Scale(Result.m_Endurance, Rates.m_Endurance);
    Scale(Result.m_MagicAttack_maybe, Rates.m_Attack);
    Scale(Result.m_Attack, Rates.m_Attack);

    return Result;
}
