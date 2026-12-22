#include "libtp/rs/PassDOF.h"

namespace tp::rs
{

void PassDOF::Record(rhi::CommandList& Commands, gx::PfxSystem& Effects, const gx::DofPass::Inputs& Sources, uint32_t FrameSlot)
{
    Commands.BeginEvent(L"Depth Of Field");
    Effects.RenderDepthOfField(Commands, Sources, FrameSlot);
    Commands.EndEvent();
}

} // namespace tp::rs
