#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "wwise/AkPropBundle.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkIndexable.h"

struct AkRtpcSubscription;

/** @brief The numbers of a modulator's settings; not the same as AkPropId. The defaults are at 0x14152F070 (measured). */
enum AkModulatorPropId : uint8_t
{
    AkModulatorPropId_Scope = 0,
    AkModulatorPropId_StopsPlayback = 1,
    AkModulatorPropId_LfoDepth = 2,     // percent
    AkModulatorPropId_LfoAttack = 3,    // seconds
    AkModulatorPropId_LfoFrequency = 4, // Hz
    AkModulatorPropId_LfoWaveform = 5,
    AkModulatorPropId_LfoSmoothing = 6,         // percent
    AkModulatorPropId_LfoPulseWidth = 7,        // percent; only for waves that are not in the game
    AkModulatorPropId_LfoPhase = 8,             // degrees
    AkModulatorPropId_EnvelopeAttack = 9,       // seconds
    AkModulatorPropId_EnvelopeAttackCurve = 10, // percent
    AkModulatorPropId_EnvelopeDecay = 11,       // seconds
    AkModulatorPropId_EnvelopeSustain = 12,     // percent
    AkModulatorPropId_EnvelopeSustainTime = 13, // seconds; negative: until it is let go of
    AkModulatorPropId_EnvelopeRelease = 14,     // seconds
    AkModulatorPropId_TimeDuration = 16,        // seconds
    AkModulatorPropId_TimeLoops = 17,
    AkModulatorPropId_TimeRate = 18,
    AkModulatorPropId_TimeDelay = 19, // seconds
};

/** @brief Who shares one running modulator. */
enum class AkModulatorScope : int32_t
{
    Voice = 0, // every sound has its own
    Note = 1,  // all sounds of one event on one object
    GameObject = 2,
    Global = 3,
};

/** @brief A slow wave between 0 and Depth. */
struct AkLfoSettings
{
    enum class Waveform : int32_t
    {
        Sine = 0,
        Random = 5, // a new value every turn
    };

    float m_Depth = 1.0f;
    float m_Frequency = 1.0f;
    float m_Smoothing = 0.0f; // 0 to 1
    Waveform m_Waveform = Waveform::Sine;
};

/** @brief From 0 up to 1, down to Sustain, and there it stays. Its end is not built: nothing in the game lets go of one. */
struct AkEnvelopeSettings
{
    uint32_t m_AttackFrames = 0;
    float m_AttackCurve = 0.5f; // how high it is in the middle of the attack
    uint32_t m_DecayFrames = 0;
    float m_Sustain = 1.0f;
};

/** @brief The time since it was set off, in seconds. */
struct AkTimeSettings
{
    uint32_t m_DurationFrames = 0; // it stays there
};

/**
 * @brief A value that moves by itself from the moment on in which a sound sets it off, and that volume, pitch and filters can follow like a
 * value of the game. After Wwise's class of that name and the three below it (0x1409E34C0, 0x1409E1110, 0x1409E0920, 0x1409E1960, read).
 */
class CAkModulator final : public CAkIndexable
{
public:
    enum class Kind : uint8_t
    {
        Lfo,
        Envelope,
        Time,
    };

    CAkModulator(uint32_t Id, Kind Type) noexcept : CAkIndexable(Id), m_Kind(Type) {}

    bool SetInitialValues(AkRecordReader& Record);

    Kind GetKind(void) const noexcept { return m_Kind; }
    AkModulatorScope GetScope(void) const noexcept { return m_Scope; }
    const AkLfoSettings& GetLfo(void) const noexcept { return m_Lfo; }
    const AkEnvelopeSettings& GetEnvelope(void) const noexcept { return m_Envelope; }
    const AkTimeSettings& GetTime(void) const noexcept { return m_Time; }

    /** @brief True for those that change a volume as a factor on the samples, not in decibels once a tick. Slot 6. */
    bool CanMoveGain(void) const noexcept { return m_Kind != Kind::Time; }

    /** @brief Whether a volume follows it. Then it can be worked out for every frame. +0x70, 0x14098CAA0 (read). */
    bool MovesGain(void) const noexcept { return m_bMovesGain; }
    void SetMovesGain(void) noexcept { m_bMovesGain = true; }

private:
    Kind m_Kind;
    AkModulatorScope m_Scope = AkModulatorScope::Voice;
    AkLfoSettings m_Lfo;
    AkEnvelopeSettings m_Envelope;
    AkTimeSettings m_Time;
    bool m_bMovesGain = false;
};

/** @brief A modulator that has been set off. After Wwise's class of that name (0x140A13FE0 and 0x1409E3FB0, read). */
class CAkModulatorCtx
{
public:
    virtual ~CAkModulatorCtx(void) = default;

    CAkModulatorCtx(const CAkModulatorCtx&) = delete;
    CAkModulatorCtx& operator=(const CAkModulatorCtx&) = delete;

    static std::shared_ptr<CAkModulatorCtx> Create(const CAkModulator& Modulator);

    /** @brief From the beginning. @param StartFrame of the sound that sets it off, from the start of the next tick */
    void Start(uint32_t StartFrame);

    /** @brief One tick on. Without it, the value stays where it is. */
    void Move(void);
    void Hold(void);

    /** @brief A sound that is not paused says so in every tick. */
    void Want(void) noexcept { m_bIsWanted = true; }
    bool TakeWanted(void) noexcept { return std::exchange(m_bIsWanted, false); }

    float GetLast(void) const noexcept { return m_Last; }   // at the end of the tick before
    float GetValue(void) const noexcept { return m_Value; } // at the end of this one
    float GetPeak(void) const noexcept { return m_Peak; }   // the highest in between

    /** @brief The value on every frame of the tick; empty for one that goes from the last value to this one in a line. */
    const std::vector<float>& GetSamples(void) const noexcept { return m_Samples; }

protected:
    CAkModulatorCtx(void) = default;

    virtual void OnStart(void) = 0;

    /** @brief Sets m_Value, m_Peak and perhaps m_Samples. Start is what m_Elapsed was before this tick. */
    virtual void OnMove(uint32_t Start) = 0;

    uint32_t m_StartFrame = 0; // +0x68
    uint32_t m_Elapsed = 0;    // +0x70, frames
    float m_Last = 0.0f;       // +0x80
    float m_Value = 0.0f;
    float m_Peak = 0.0f;
    std::vector<float> m_Samples;

private:
    bool m_bIsWanted = false;
};

/** @brief 0x1409E5F30, 0x1409E4B50 and 0x1409E6F50 (read). */
class CAkLfoCtx final : public CAkModulatorCtx
{
public:
    explicit CAkLfoCtx(const AkLfoSettings& Settings) noexcept : m_Settings(Settings) {}

    /** @brief The random numbers it goes on from; for tests. */
    void SetSeed(uint64_t Seed) noexcept { m_Seed = Seed; }

private:
    void OnStart(void) override;
    void OnMove(uint32_t Start) override;
    float MakeSample(void) noexcept;

    AkLfoSettings m_Settings;
    float m_Smoothed = 0.0f; // the last output, as the smoothing sees it
    float m_InputFactor = 1.0f;
    float m_FeedbackFactor = 0.0f;
    float m_Phase = 0.0f; // radians for a sine, turns for the others
    float m_PhaseStep = 0.0f;
    uint64_t m_Seed = 0;
};

/**
 * @brief 0x140A13A80, 0x1409E56C0 for a value per tick, 0x1409E50A0 for one per frame (read).
 *
 * Differs from retail on purpose: with neither attack nor decay, an overflow makes retail take the first tick for the beginning of the
 * release. No envelope of the game is like that.
 */
class CAkEnvelopeCtx final : public CAkModulatorCtx
{
public:
    CAkEnvelopeCtx(const AkEnvelopeSettings& Settings, bool MovesGain) noexcept;

private:
    void OnStart(void) override;
    void OnMove(uint32_t Start) override;

    AkEnvelopeSettings m_Settings;
    bool m_bHasSamples;
    float m_StartValue = 0.0f; // where it was when it was set off again
};

/** @brief 0x1409E3FF0 and 0x1409E4E40 (read). */
class CAkTimeCtx final : public CAkModulatorCtx
{
public:
    explicit CAkTimeCtx(const AkTimeSettings& Settings) noexcept : m_Settings(Settings) {}

private:
    void OnStart(void) override {}
    void OnMove(uint32_t Start) override;

    AkTimeSettings m_Settings;
};

/** @brief All that moves one sound. */
class AkSoundModulation
{
public:
    /** @brief A volume that follows a modulator: a factor of m_Offset + m_Scale * value. 0x14098CF70 (read). */
    struct Gain
    {
        std::shared_ptr<CAkModulatorCtx> m_Ctx;
        float m_Offset;
        float m_Scale;
    };

    void Add(uint32_t ModulatorId, std::shared_ptr<CAkModulatorCtx> Ctx) { m_Contexts.emplace_back(ModulatorId, std::move(Ctx)); }
    void AddGain(std::shared_ptr<CAkModulatorCtx> Ctx, const AkRtpcSubscription& Curve);

    /** @brief 0 for one that was not set off. */
    float GetValue(uint32_t ModulatorId) const noexcept;

    /** @brief The highest factor in this tick, by which it is seen whether the sound can be heard at all. 0x140A050A0 (read). */
    float GetPeakGain(void) const noexcept;

    /** @brief On samples whose channels lie side by side. 0x140A00C50 (read). */
    void ApplyGains(float* Samples, uint32_t ChannelCount, uint32_t StartFrame, uint32_t FrameCount) const noexcept;

    /** @brief The modulators only go on while a sound that has them does. */
    void Want(void) const noexcept;

private:
    CAkModulatorCtx* Find(uint32_t ModulatorId) const noexcept;

    std::vector<std::pair<uint32_t, std::shared_ptr<CAkModulatorCtx>>> m_Contexts;
    std::vector<Gain> m_Gains;
};

/** @brief All modulators that have been set off. After Wwise's class of that name (0x14098DEF0, 0x1409E4100 and 0x14098D840, read). */
class CAkModulatorMgr
{
public:
    /** @brief Who sets a modulator off. */
    struct Trigger
    {
        AkGameObjectId m_ObjectId;
        AkPlayingId m_PlayingId;
        uint64_t m_SoundNumber;
        bool m_bIsFirst; // else the sound follows another one, and only shares what is still running
        uint32_t m_StartFrame;
    };

    /** @brief The one that belongs to the scope, set off or set off again; null when there is none to share. */
    std::shared_ptr<CAkModulatorCtx> Start(const CAkModulator& Modulator, const Trigger& Cause);

    /** @brief One tick on for all that are wanted; what no sound has any more is let go of, unless it is for everything. */
    void Move(void);
    void Clear(void) noexcept { m_Contexts.clear(); }
    size_t GetCount(void) const noexcept { return m_Contexts.size(); }

private:
    using Key = std::tuple<uint32_t, AkGameObjectId, AkPlayingId, uint64_t>; // the modulator, and what the scope tells apart

    struct Running
    {
        std::shared_ptr<CAkModulatorCtx> m_Ctx;
        AkModulatorScope m_Scope;
    };

    std::map<Key, Running> m_Contexts;
};
