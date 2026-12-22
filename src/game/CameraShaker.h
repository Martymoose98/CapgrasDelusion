#pragma once

#include <cstdint>
#include <unordered_map>

#include "game/CameraShakes.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/** @brief A shake of the table. 76 bytes. */
struct CameraShakeRow
{
    uint32_t m_Hash;
    tp::fnd::RelPtr<char> m_Name;
    uint32_t m_Unknown08[2];  // 0 in all
    float m_Near;             // up to here it has its full strength, if whoever asks says where it is
    float m_Far;              // and from here on none
    uint8_t m_bAlways;        // also when the camera is far from what it looks at
    CameraShakeParam m_Param; // +0x1C
};

/** @brief The older kind, which only moves the camera to the sides, up and down. 44 bytes. */
struct CameraShakeShortRow
{
    uint32_t m_Hash;
    tp::fnd::RelPtr<char> m_Name;
    uint32_t m_Unknown08[2];
    float m_Amplitude;
    float m_Speed;
    float m_Seconds;
    float m_Bend;
    float m_Unread20[2]; // 1250 and 300 in all
    uint8_t m_Unread28;
};

/** @brief camera_shake_param.bxon. Type name from the file. */
struct CameraShakeParamPackage
{
    static constexpr uint32_t kTypeId = 0x18731A57;

    uint32_t m_ShortRowCount;
    tp::fnd::RelPtr<CameraShakeShortRow> m_ShortRows;
    uint32_t m_RowCount;
    tp::fnd::RelPtr<CameraShakeRow> m_Rows;
    uint32_t m_EnemyRowCount; // which shake goes with an enemy's step or blow; nobody asks for them here yet
    tp::fnd::RelPtr<uint8_t> m_EnemyRows;
    float m_Farthest; // metres; a camera further than this from what it looks at is only shaken by those that always do
};

static_assert(sizeof(CameraShakeRow) == 76 && offsetof(CameraShakeRow, m_Param) == 28 && sizeof(CameraShakeShortRow) == 44);

/** @brief Shakes the camera by the name of a row. Class name from RTTI (0x140AE4EE0). */
class camera_shaker
{
public:
    /** @brief A row as it is used, whichever kind it was in the file. */
    struct Entry
    {
        CameraShakeParam m_Param;
        float m_Near = -1.0f;
        float m_Far = -1.0f;
        bool m_bAlways = false;
    };

    static camera_shaker& GetInstance(void);

    void LoadFiles(void);
    bool AreFilesLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }
    void Finalize(void) noexcept;

    /** @brief 0x14063FF00 (read), but for the rows of the enemies. */
    void TakeTable(const CameraShakeParamPackage& Table);

    /** @brief 0x140640720 (read). @param pPlace what it comes from; none: it has its full strength. */
    bool ShakeByName(const char* pName, ShakeLayer Layer, const tp::K_MATH::CVector* pPlace = nullptr);

    /** @brief 0x140640580 (read): the same with a row that is in no table. */
    bool ShakeBy(const Entry& Row, ShakeLayer Layer, const tp::K_MATH::CVector* pPlace = nullptr);

private:
    void ReadTable(void);

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    std::unordered_map<uint32_t, Entry> m_Rows;      // +0x08, by the hash of the name
    std::unordered_map<uint32_t, Entry> m_ShortRows; // +0x38
    float m_Farthest = 0.0f;                         // +0x4A0
    bool m_bHasTable = false;
};
