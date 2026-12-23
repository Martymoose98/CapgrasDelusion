#pragma once

#include <cstdint>
#include <optional>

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

    /** @brief _ChangeCameraWithLerpParam, 0x1406E5040 (read): the same, and how it goes. */
    void Change(Which Camera, const LerpOption& Option, CameraBlend Blend);

    /**
     * @brief _ChangeCameraStatus, 0x140343650 with 0x140346B30 (read): a row of the map's, and the camera that it is for.
     * @param Seconds until it is there; below 0 the free camera begins again behind the player
     */
    void ChangeStatus(int32_t Number, float Seconds, CameraBlend Blend);

    /** @brief _ChangeCameraStatusWithLerpParam, 0x1406E4F10 with 0x140343780 (read). */
    void ChangeStatus(int32_t Number, const LerpOption& Option, CameraBlend Blend);

    /**
     * @brief _SetFreeCameraDirection, 0x1403469E0 (read): a row for the free camera, which may turn to where the row looks.
     * @param ToNearerSide the other way round if that is nearer
     */
    void SetFreeDirection(int32_t Number, float Seconds, bool Turns, bool ToNearerSide);

    /**
     * @brief From now on between two rows, by where the player is on the way from one place to the other. _SetCameraStatusPathWithPosition,
     * 0x1406F79C0 with 0x140347580 (read).
     */
    void SetPath(int32_t From, int32_t To, const tp::K_MATH::CVector& Begin, const tp::K_MATH::CVector& End) noexcept;
    void ResetPath(void) noexcept { m_Path.reset(); }

    /** @brief Once a frame, before the cameras. 0x140347810 (read), but for ways along a rail. */
    void Update(void);

private:
    struct Path
    {
        int32_t m_From;
        int32_t m_To;
        tp::K_MATH::CVector m_Begin; // +0x340 of the manager
        tp::K_MATH::CVector m_End;   // +0x350
    };

    /** @brief The camera that a number stands for, ready to be shown; null for one that is not built. */
    CCamera* Prepare(Which Camera) const;
    const CameraStatus* FindStatus(int32_t Number) const noexcept;
    void UseFixed(const CameraStatus& Status, const LerpOption& Option, CameraBlend Blend);

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    int32_t m_Number = kNone;   // +0x370 of the manager
    std::optional<Path> m_Path; // +0x36C says which kind

    static constexpr int32_t kNone = -1;
};
