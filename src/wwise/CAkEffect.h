#pragma once

#include <cstdint>
#include <span>

/** @brief The plug-ins that change a sound. The lowest four bits of the number are the kind, 3 for an effect. */
enum AkEffectPlugin : uint32_t
{
    AkEffectPlugin_ParametricEq = 0x00690003,
    AkEffectPlugin_Delay = 0x006A0003,
    AkEffectPlugin_Compressor = 0x006C0003,
    AkEffectPlugin_PeakLimiter = 0x006E0003,
    AkEffectPlugin_MatrixReverb = 0x00730003,
    AkEffectPlugin_RoomVerb = 0x00760003,
    AkEffectPlugin_GuitarDistortion = 0x007E0003,
    AkEffectPlugin_Meter = 0x00810003,
};

/**
 * @brief A plug-in at work on a bus or on a sound. After Wwise's interface for effects that change a block in place; the settings, which
 * have an object of their own there, are part of it here.
 */
class CAkEffect
{
public:
    CAkEffect(void) = default;
    virtual ~CAkEffect(void) = default;

    CAkEffect(const CAkEffect&) = delete;
    CAkEffect& operator=(const CAkEffect&) = delete;

    /** @brief The settings as a bank has them. False when there are too few bytes. Comes before Init. */
    virtual bool SetParamsBlock(std::span<const uint8_t> Bytes) = 0;

    /** @brief One setting that follows a value of the game, by the plug-in's own number for it. */
    virtual void SetParam(uint16_t ParamId, float Value) = 0;

    virtual void Init(uint32_t ChannelCount, uint32_t SampleRate) = 0;

    /**
     * @brief Changes one block, one array per channel. The count is always the same.
     * @param HasInput false when nothing plays any more; the block is silent then, and the effect can let its own sound die away
     * @return false when that has happened; an effect without a sound of its own returns HasInput
     */
    virtual bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) = 0;
};
