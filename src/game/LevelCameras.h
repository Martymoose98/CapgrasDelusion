#pragma once

#include <cstdint>

#include "game/CCamera.h"
#include "game/CameraStatus.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief Which camera shows a map, and by which of the map's rows: for its scripts. In retail a table at 0x1432E9310 and functions of the
 * camera manager; the class is ours.
 */
class LevelCameras
{
public:
    /** @brief The numbers of _ChangeCamera. */
    enum class Which : int32_t
    {
        Free = 0,
        Fixed = 1,
        Unknown2 = 2,
        Unknown3 = 3,
        LookAtEnemy = 4,
        LookAtGrapple = 5,
    };

    static LevelCameras& GetInstance(void);

    /** @brief Asks for the map's rows. In 0x1403B0DF0 (read), which asks for rails, too; those are not built. */
    void Load(const char* pMapName);
    bool IsLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }
    void Unload(void) noexcept;

    /** @brief The row, or the one that counts when there is none. 0x140345D40 (read). */
    const CameraStatus& GetStatus(int32_t Number) const noexcept;

    /** @brief _ChangeCamera, 0x1406E4B50 (read): to another camera within some seconds. */
    void Change(Which Camera, float Seconds, CameraBlend Blend);

    /**
     * @brief _ChangeCameraStatus, 0x140343650 with 0x140346B30 (read): a row of the map's, and the camera that it is for.
     * @param Seconds until it is there; below 0 the free camera begins again behind the player
     */
    void ChangeStatus(int32_t Number, float Seconds, CameraBlend Blend);

private:
    void UseFixed(const CameraStatus& Status, float Seconds, CameraBlend Blend);

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    int32_t m_Number = kNone; // +0x370 of the manager

    static constexpr int32_t kNone = -1;
};
