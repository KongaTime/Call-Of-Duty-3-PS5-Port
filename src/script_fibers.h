#pragma once

#include <cstdint>
#include <rex/ppc/func.h>

namespace cod3 {
struct ScriptResult {
  bool finished = false;
  uint32_t jump_address = 0;
  int jump_value = 0;
};

ScriptResult StartScript(PPCContext& context, uint8_t* base, uint32_t key, PPCFunc* entry);
ScriptResult ResumeScript(uint32_t key);
bool YieldScript(uint32_t jump_address, int jump_value);
void DestroyScript(uint32_t key);
}
