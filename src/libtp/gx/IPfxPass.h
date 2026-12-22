#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "libtp/gx/PictureTarget.h"

namespace tp::gx
{

class PfxSystem;

/**
 * @brief A target that PfxSystem lends. Retail counts who holds one, and the last who lets go of it gives it back (0x1408F19A0, read): here
 * a shared pointer does.
 */
using BorrowedTarget = std::shared_ptr<const PictureTarget>;

/** @brief R16G16B16A16_FLOAT: what the chain keeps its pictures in, PfxSystem +0x20 (read). */
static constexpr auto kPictureFormat = static_cast<rhi::Format>(13);

/** @brief What the passes of the chain hand on to each other. The numbers are read in 0x1408953C0 and in the passes' constructors. */
enum class PfxSlot : uint32_t
{
    Color = 0, // the picture itself: a pass that changes it puts its own here
    Depth = 1,
    Velocity = 2,
    LinearDepth = 3,
    Luminance = 5,        // LumaPass has it as its output, but leaves it empty
    Brightness = 7,       // what is bright enough for a bloom
    ColorBeforeBloom = 8, // the picture as it was when a pass first asked for this one; the name is ours
    Count = 10,
};

/**
 * @brief One step of the post effects. Class name from RTTI, as those of the 24 classes behind it; the vtable's 13 functions are read,
 * their names are ours.
 */
class IPfxPass
{
public:
    virtual ~IPfxPass(void) = default;

    virtual bool Initialize(PfxSystem& Owner) = 0;                          // slot 1
    virtual void Execute(PfxSystem& Owner, rhi::CommandList& Commands) = 0; // slot 2
    virtual void Finalize(void) = 0;                                        // slot 3

    /** @brief Borrows the targets for one Execute. */
    virtual bool AllocateOutputs(PfxSystem&) { return true; } // slot 4
    virtual void ReleaseOutputs(PfxSystem&) {}                // slot 5

    virtual uint32_t GetInputCount(void) const noexcept = 0;                               // slot 6
    virtual uint32_t GetOutputCount(void) const noexcept = 0;                              // slot 7
    virtual void SetInput(uint32_t Index, const PictureTarget* Picture) noexcept = 0;      // slot 8
    virtual BorrowedTarget GetOutput(uint32_t Index) const noexcept = 0;                   // slot 9
    virtual PfxSlot GetInputSlot(uint32_t Index) const noexcept = 0;                       // slot 10
    virtual PfxSlot GetOutputSlot(uint32_t Index) const noexcept = 0;                      // slot 11
    virtual bool IsEnabled([[maybe_unused]] const PfxSystem& Owner) const { return true; } // slot 12
};

/** @brief The bookkeeping of a pass with so many pictures. Class name and parameters from RTTI. */
template <uint32_t InputCount, uint32_t OutputCount>
class PfxPassBase : public IPfxPass
{
public:
    using InputSlots = std::array<PfxSlot, InputCount>;
    using OutputSlots = std::array<PfxSlot, OutputCount>;

    PfxPassBase(const InputSlots& Inputs, const OutputSlots& Outputs) noexcept : m_InputSlots(Inputs), m_OutputSlots(Outputs) {}

    uint32_t GetInputCount(void) const noexcept override { return InputCount; }
    uint32_t GetOutputCount(void) const noexcept override { return OutputCount; }
    void SetInput(uint32_t Index, const PictureTarget* Picture) noexcept override { m_Inputs[Index] = Picture; }
    BorrowedTarget GetOutput(uint32_t Index) const noexcept override { return m_Outputs[Index]; }
    void ReleaseOutputs(PfxSystem&) override { m_Outputs = {}; }
    PfxSlot GetInputSlot(uint32_t Index) const noexcept override { return m_InputSlots[Index]; }
    PfxSlot GetOutputSlot(uint32_t Index) const noexcept override { return m_OutputSlots[Index]; }

protected:
    std::array<const PictureTarget*, InputCount> m_Inputs = {}; // null: nobody has made it in this frame
    std::array<BorrowedTarget, OutputCount> m_Outputs;

private:
    InputSlots m_InputSlots;
    OutputSlots m_OutputSlots;
};

} // namespace tp::gx
