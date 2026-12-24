#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "libtp/fnd/RelPtr.h"

/** @brief nier_staff_roll.bxon: everybody who has worked on it, one below the other. Type name from the file. */
struct StaffRollEnumArrayParam
{
    static constexpr uint32_t kTypeId = 0x3352209D;

    /** @brief The names of the parts are ours, by 0x14042C4E0 (read). */
    struct Row
    {
        tp::fnd::RelPtr<char> m_Text;
        tp::fnd::RelPtr<char> m_First; // these two stand behind it in brackets,
        tp::fnd::RelPtr<char> m_Second;
    };

    uint32_t m_Count;
    tp::fnd::RelPtr<Row> m_Rows;
};

/** @brief exclusion_staff_data.bxon: which rows are left out at which end of the story. Type name from the file. */
struct ExclusionStaffListParam
{
    static constexpr uint32_t kTypeId = 0x0A788F84;
    static constexpr size_t kEndings = 6;

    struct List
    {
        uint32_t m_Count;
        tp::fnd::RelPtr<int32_t> m_Rows;
    };

    List m_Lists[kEndings];
};

/** @brief original_staff_data.bxon: those of the older game, a text for each row. Type name from the file. */
struct OriginalStaffRollArrayParam
{
    static constexpr uint32_t kTypeId = 0x50947601;

    uint32_t m_Count;
    tp::fnd::RelPtr<tp::fnd::RelPtr<char>> m_Rows;
};

static_assert(sizeof(StaffRollEnumArrayParam::Row) == 12 && sizeof(ExclusionStaffListParam) == 48);

/**
 * @brief The rows of the credits on their way up, without their picture. CStaffRollTask in retail (vtable 0x140BAA910), which moves the
 * places from frame to frame and hands each one that has left the picture to the next row (0x14042C1B0, read); here the place of a row
 * follows from the time alone.
 */
class StaffRoll
{
public:
    /** @brief What is rolled. The numbers are those of _StartStaffRoll; the last one is only for the options. */
    enum class List : int32_t
    {
        EndingA = 0,
        EndingB = 1,
        EndingC = 2,
        EndingD = 3,
        Broken = 4, // white on black, and over in a moment
        EndingE = 5,
        OlderGame = 6,
    };

    static constexpr float kPictureHeight = 1080.0f;

    /** @brief What the rows say. 0x14042C800 and 0x14042C4E0 (read). */
    static std::vector<std::string> MakeRows(const StaffRollEnumArrayParam& All, const ExclusionStaffListParam& LeftOut, List Which);
    static std::vector<std::string> MakeRows(const OriginalStaffRollArrayParam& All);

    /**
     * @param RowHeight from one row to the next in the picture
     * @param Places how many rows the picture can show at once
     * @param Seconds how long it takes until the last one has gone, but for one row's height
     */
    void Begin(std::vector<std::string> Rows, float RowHeight, size_t Places, float Seconds);

    /** @brief One frame. The first one shows them where they begin. 0x14042B830 and 0x14042CA70 (read). */
    void Update(float DeltaSeconds) noexcept;

    /** @brief The last one has left the picture, or it takes too long. */
    bool IsOver(void) const noexcept;

    struct Shown
    {
        size_t m_Row = 0;
        float m_Y = 0.0f; // the middle of the row, from the upper edge of the picture
    };

    /** @brief Which row has one of the places now; none when there is no row left for it. */
    std::optional<Shown> GetShown(size_t Place) const noexcept;
    const std::string& GetText(size_t Row) const { return m_Rows.at(Row); }
    size_t GetCount(void) const noexcept { return m_Rows.size(); }

    /** @brief How long it may take at most: 0x14042BC50 (read) has another time for the options. */
    void SetLongest(float Seconds) noexcept { m_Longest = Seconds; }

    static constexpr float kLongestInStory = 325.0f;   // 0x140BAA9CC
    static constexpr float kLongestInOptions = 385.0f; // 0x140BAA9D0

private:
    float GetWay(void) const noexcept { return static_cast<float>(m_Speed * m_Seconds); }

    std::vector<std::string> m_Rows;
    float m_RowHeight = 0.0f;
    size_t m_Places = 0;
    float m_Speed = 0.0f; // of the picture's points, each second
    double m_Seconds = 0.0; // a sum of up to 90000 frames
    float m_Longest = kLongestInStory;
    bool m_bHasBegun = false;
};
