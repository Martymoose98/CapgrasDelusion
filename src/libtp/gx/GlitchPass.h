#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

class PfxSystem;

/** @brief The numbers of pfx_glitch_p, by its reflection. */
struct CbGlitch
{
    float m_Drift[2] = {};
    float m_Jitter[2] = {}; // from which chance on a line moves, and how far
    float m_Jump[2] = {};
    float m_Shake = 0.0f;
    uint32_t m_Seed = 0;
    float m_ScreenSize[2] = {};
    float m_ScreenSizeInverse[2] = {};
    uint32_t m_BlockSize = 0;
    uint32_t m_BlockSizeSub = 0;
    float m_BlockStrength = 0.0f;
    float m_BlockStrengthSub = 0.0f;
    uint32_t m_BlockStride = 0;
    uint32_t m_BlockSeed1 = 0;
    uint32_t m_BlockSeed2 = 0;
    uint32_t m_Padding4C = 0;
};

static_assert(sizeof(CbGlitch) == 80);

/** @brief Numbers that look like chance, always the same ones: xorshift with 128 bits. */
class GlitchRandom
{
public:
    /** @brief From 0 to 1. 0x1407B4500 (read). */
    float GetPart(void) noexcept;

    /** @brief From Least to Greatest, both included. 0x1407B45C0 (read). */
    uint32_t GetNumber(uint32_t Least, uint32_t Greatest) noexcept;

private:
    uint32_t Advance(void) noexcept;

    std::array<uint32_t, 4> m_State = { 0x7F8B264A, 0x71793E99, 0xC75A5509, 0xE3B9B9A6 }; // 0x1407B44E0 (read)
};

/**
 * @brief A disturbed picture: lines that jump and tremble, colours beside each other, blocks in the wrong place. Class name from RTTI (vtable
 * 0x140D0BBC8). It is not in PfxSystem's chain: tp::rs::PassGlitchNoise runs it over the finished picture, menus and all.
 */
class GlitchPass
{
public:
    bool Initialize(PfxSystem& Owner); // 0x140905480 (read)

    /** @brief 0x140905550 (read). */
    void Execute(const PfxSystem& Owner, rhi::CommandList& Commands, const PictureTarget& Source, const PictureTarget& Target,
                 float Seconds, float DeltaSeconds, uint32_t FrameSlot);

    /** @brief Goes one frame on. */
    CbGlitch Update(const GlitchSetting& Setting, float Seconds, float DeltaSeconds, uint32_t Width, uint32_t Height) noexcept;

private:
    rs::ScreenProgram m_Program;
    PassConstants<CbGlitch> m_Constants;
    float m_JumpPlace = 0.0f;    // +0xA8
    float m_BlockTime = 0.0f;    // +0xAC: the blocks change at half the usual speed
    uint32_t m_BlockSeed1 = 71;  // +0xB0
    uint32_t m_BlockSeed2 = 113; // +0xB4
    uint32_t m_BlockStride = 1;  // +0xB8
    GlitchRandom m_Random;       // +0xC4
};

} // namespace tp::gx
