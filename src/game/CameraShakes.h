#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "game/Shake.h"

/** @brief How the camera shakes: its place in metres, and its turn in half turns about the axes x, y and z of the amplitudes. */
struct CameraShakeParam
{
    ShakeParam m_Place;
    ShakeParam m_Turn;
};

/** @brief Who shakes it. Each has a shake for itself; a new one takes the place of the last. */
enum class ShakeLayer : uint8_t
{
    Hit = 0,       // a blow that hits, 0x1406A89D0
    Script = 1,    // _ShakeSelfCameraSnow
    Action = 2,    // command 188
    Enemy = 3,     // a giant that strikes, 0x1402D2870
    ScriptKey = 4, // _ShakeCameraWithParamKey
};

/** @brief The shakes of the camera manager, 5 of 200 bytes at +0x4D8. The name is ours. */
class CameraShakes
{
public:
    /** @brief 0x140349600 (read). @param Strength from 0 to 1. */
    void Start(ShakeLayer Layer, const CameraShakeParam& Param, float Strength) noexcept;

    void Stop(ShakeLayer Layer, float Seconds) noexcept; // 0x14034A410 (read)
    void StopAll(void) noexcept;                         // 0x14034A380 (read)

    /** @brief The player's option. 0x1411FE05C; a new save has it on (0x1403B3110, read). */
    void SetEnabled(bool Value) noexcept { m_bIsEnabled = Value; }

    /** @brief One frame: moves and turns the matrix of the picture. 0x140348440 (measured in retail's code). */
    void Update(tp::K_MATH::CMatrix& Matrix, float Seconds) noexcept;

private:
    static constexpr size_t kLayers = 5;

    struct Both
    {
        Shake m_Place;
        Shake m_Turn; // +0x60
    };

    std::array<Both, kLayers> m_Layers;
    bool m_bIsEnabled = true;
};
