#pragma once

#include <cstdint>
#include <span>

#include "game/CCamera.h"
#include "game/CTask.h"
#include "game/TitleEffects.h"

/** @brief The bits of the system save's word at +4 (0x1411FDF84). Which ending each stands for is inferred: docs/title_scene.md. */
enum EndingFlag : uint32_t
{
    kEndingA_maybe = 0x01,
    kEndingB_maybe = 0x02,
    kEndingC_maybe = 0x04,
    kEndingD = 0x08,
    kEndingE = 0x20,
};

/** @brief The title's camera, which stands still. Class name from RTTI, there a CFreeCamera, of which it uses nothing (read). */
class TitleCamera final : public CCamera
{
public:
    /** @brief 0x14042D310 (read). */
    void Calculate(bool IsActive, float Seconds) override;
};

/**
 * @brief The title's 3D scene: which half of the level is shown, the effect and the camera. Class name from RTTI (vtable 0x140BAAFB8).
 */
class CTitleTask final : public CTask
{
public:
    static constexpr int32_t kId = 55; // 0x14042B570
    static constexpr int32_t kPriority = 3;

    /** @brief 0x1412CED60, a static object. */
    static CTitleTask& GetInstance(void);

    /** @brief The endings the system save knows. Ours: retail reads them from the save. */
    void SetEndings(uint32_t Flags) noexcept { m_Endings = Flags; }

    /** @brief The menu has been updated at least once; before that nothing is shown. 0x1404EF2B0 sets it (read). */
    void SetMenuReady(void) noexcept { m_bMenuReady = true; }

    /** @brief 0x14042CBF0 (read). */
    void OnStart(int32_t Argument) override;

    /** @brief 0x14042CE10 (read). */
    void OnEnd(int32_t Argument) override;

    /** @brief 0x14042CE60 (read). */
    void Update(float DeltaSeconds) override;

    /** @brief The meshes of the effect that plays. */
    std::span<const EffectModel> GetEffectModels(void) const noexcept { return m_Effects.GetModels(); }

private:
    void ShowScene(uint32_t PartGroup, uint32_t HiddenPartGroup, uint8_t LightGroup, uint8_t HiddenLightGroup);

    uint32_t m_Endings = 0;
    bool m_bMenuReady = false; // +0x54
    TitleEffects m_Effects;    // +0x48 is the handle of the one that plays
    TitleCamera m_Camera;      // 0x144B1CB70, an object of its own there
};
