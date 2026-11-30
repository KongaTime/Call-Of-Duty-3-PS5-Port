#include "generated/default/cod3_pch.h"

DECLARE_REX_FUNC(sub_824EEBA0);

// Mirror Clippy95's Call of Duty 3 TU0 "Remove Grass" patch: return from the
// grass pass before it submits the geometry that can stretch across the scene.
// ReXGlue's generated entry point is weak, so direct and indirect calls both
// resolve to this native override without changing the disc image.
extern "C" void sub_823F7A60(PPCContext&, uint8_t*) {}

// This loop runs after the mission loader finishes. Unlock the game's skip
// button here and let its original loop handle input and movie cleanup.
extern "C" void sub_824EEBA0(PPCContext& ctx, uint8_t* base) {
  constexpr uint32_t kBriefingSkipThreshold = 0x82A2A258;
  REX_STORE_U32(kBriefingSkipThreshold, 0);
  __imp__sub_824EEBA0(ctx, base);
}
