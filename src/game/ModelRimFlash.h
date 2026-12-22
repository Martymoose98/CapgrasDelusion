#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/ActionCommandExecutor.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{

/** @brief How a number goes up and down, again and again: seconds of each part, and the power that bends the ways. 20 bytes. */
struct FlashWave
{
    float m_Rise;
    float m_High;
    float m_Fall;
    float m_Low;
    float m_Power;

    /** @brief What it is after so many seconds, between the two ends. 0x1406A3BF0 (read). */
    float Get(double Seconds, float Low, float High) const noexcept;
};

/** @brief A number between two ends, with a wave of its own or with that of the flash. */
struct FlashNumber
{
    float m_Low;
    float m_High;
    uint32_t m_bHasWave;
    tp::fnd::RelPtr<FlashWave> m_Wave;
};

/** @brief Its edges light up for a while: a row of model_rim_flash.bxon. The names of the fields are ours; read in 0x1406A56E0 and 0x1406A5B40. */
struct ModelRimFlashParam
{
    float m_Seconds; // below 0: until somebody ends it
    float m_Delay;
    uint32_t m_Rank; // a higher one covers the others, one of the same takes the place of the other
    float m_Unknown0C;
    float m_FadeIn;  // seconds
    float m_FadeOut; // at its own end
    float m_FadeOutWhenStopped;
    float m_LowColor[4];  // +0x1C
    float m_HighColor[4]; // +0x2C
    uint32_t m_bHasColorWave;
    tp::fnd::RelPtr<FlashWave> m_ColorWave;
    FlashNumber m_Narrowness; // +0x44: how close to the edge it stays
    FlashNumber m_Strength;   // +0x54
    FlashWave m_Wave;         // +0x64

    static constexpr size_t kColors = 3;
};

static_assert(sizeof(FlashWave) == 20 && sizeof(FlashNumber) == 16 && sizeof(ModelRimFlashParam) == 120);

/** @brief Class name from RTTI, its id from the file. The rows are in the order of their hashes. */
struct ModelRimFlashPackage
{
    static constexpr uint32_t kTypeId = 0xD79461E5;

    struct Entry
    {
        uint32_t m_Hash;
        tp::fnd::RelPtr<char> m_Name;
        ModelRimFlashParam m_Param;
    };

    uint32_t m_Count;
    tp::fnd::RelPtr<Entry> m_Entries;

    /** @brief In 0x140156FE0 (read). Null for one that there is not. */
    const ModelRimFlashParam* Find(const char* Name) const noexcept;

    /** @brief Whether all of it lies in the file. Ours. */
    bool IsValid(std::span<const uint8_t> File) const noexcept;
};

/** @brief The file with the flashes. In retail a static of 0x140156FE0 looks it up when the first one is asked for. */
class ModelRimFlashFile
{
public:
    static ModelRimFlashFile& GetInstance(void);

    void LoadFiles(void);
    void Finalize(void) noexcept { m_Files = {}; }

    const ModelRimFlashParam* Find(const char* Name) const noexcept;

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
};

/** @brief The flashes of one model. +0x13D48 of an actor; the name of the class is ours. */
class ModelRimFlashes
{
public:
    // Numbers by which the game ends its own again, as they stand at the calls.
    static constexpr int32_t kItem = 1000;
    static constexpr int32_t kItemLasts = 1001;
    static constexpr int32_t kWeaponChange = 1100;
    static constexpr int32_t kNoMagic = 3000;
    static constexpr int32_t kScript = 5000;

    /** @brief The colour is that of the light, not of a screen. */
    struct Light
    {
        tp::K_MATH::CVector m_Color;
        float m_Narrowness = 1.0f;
    };

    /** @brief One more, or the one of the same rank anew. 0x1406A7760 (read). @param Id for Stop */
    void Play(const ModelRimFlashParam& Param, int32_t Id);

    /** @brief Ends all with this number, little by little if they have time for that. 0x1406A8650 (read). */
    void Stop(int32_t Id, bool AtOnce) noexcept;
    void Clear(void) noexcept { m_Flashes.clear(); }

    /** @brief 0x1406A56E0 (read). */
    void Update(float Seconds) noexcept;

    /** @brief All of them together, or nothing. 0x1406A5B40 (read) and the colour's way to the shader in 0x140156C60. */
    std::optional<Light> Get(void) const noexcept;

private:
    enum class Phase : uint8_t
    {
        Whole,
        FadesIn,
        FadesOut,
        IsStopped,
    };

    struct Flash
    {
        const ModelRimFlashParam* m_pParam = nullptr;
        int32_t m_Id = 0;
        Phase m_Phase = Phase::Whole;
        double m_Time = 0.0;      // +0x30
        float m_Delay = 0.0f;     // +0x38
        float m_PhaseTime = 0.0f; // +0x3C

        /** @brief How much of what lies under it is still seen. */
        float GetShareBelow(void) const noexcept;
    };

    struct Values
    {
        float m_Color[ModelRimFlashParam::kColors] = {};
        float m_Strength = 0.0f;
        float m_Narrowness = 1.0f;
    };

    static Values Evaluate(const Flash& Which) noexcept;

    std::vector<Flash> m_Flashes; // the highest rank first
};

namespace command
{

/**
 * @brief Lets edges light up while an action or a state lasts. Class name from RTTI; 0x14067C3E0 with 0x14069B7D0, and 0x140557BE0 for its
 * end (read).
 */
struct ModelRimFlash
{
    static constexpr uint32_t kType = 134;

    enum class Scope : uint8_t
    {
        Action = 0,
        State = 1,
        ForGood = 2,
    };

    /** @brief Whose edges, one bit each. */
    enum Target : uint32_t
    {
        Target_Player = 1,
        Target_Weapon = 2,
        Target_Book = 4,
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Name;
    int32_t m_Id;
    uint32_t m_Targets;
    Scope m_Scope;
};

/** @brief Ends those with a number. 0x14067C440 (read); it has no class. */
struct EndModelRimFlash
{
    static constexpr uint32_t kType = 135;

    uint32_t m_Type;
    int32_t m_Id;
    uint32_t m_Targets;
    uint8_t m_bAtOnce;
};

} // namespace command

/** @brief What an action or a state has let light up, for its end. command::ModelRimFlash::Work in retail. */
class RimFlashWork
{
public:
    void Play(const command::ModelRimFlash& Command);

    /** @brief Little by little, as if somebody had ended each. */
    void StopAll(void) noexcept;

private:
    std::vector<const command::ModelRimFlash*> m_Commands;
};

/** @brief The handlers of the two commands. */
void AddRimFlashCommands(std::span<tp::fwk::ActionCommandExecutorBase::Handler> Handlers) noexcept;

} // namespace snow
