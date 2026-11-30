#include "script_fibers.h"

#include <cstdlib>
#include <memory>
#include <unordered_map>
#include <rex/logging.h>
#include <rex/thread/fiber.h>
#if REX_PLATFORM_PS5
#include <rex/system/xthread.h>
#endif

namespace cod3 {
namespace {
using rex::thread::Fiber;

struct Script {
  PPCContext* context = nullptr;
  uint8_t* base = nullptr;
  PPCFunc* entry = nullptr;
  Fiber* fiber = nullptr;
  Fiber* caller = nullptr;
  ScriptResult result;
  bool destroy_after_switch = false;

  ~Script() {
    if (fiber) fiber->Destroy();
  }
};

thread_local std::unordered_map<uint32_t, std::unique_ptr<Script>> scripts;
thread_local Script* current_script = nullptr;
constexpr uint32_t kSchedulerJumpBuffer = 0x829EB1C0;

void RunScript(void* argument) {
  auto& script = *static_cast<Script*>(argument);
  script.entry(*script.context, script.base);
  script.result.finished = true;
  Fiber::SwitchTo(script.caller);
  std::abort();
}

ScriptResult SwitchToScript(uint32_t key, Script& script) {
#if REX_PLATFORM_PS5
  // XThread already converted the host stack before entering guest code.
  // Use that handle without referencing Fiber's private TLS variable.
  script.caller = current_script ? current_script->fiber
                                 : rex::system::XThread::GetCurrentThread()->main_fiber();
  if (!script.caller) std::abort();
#else
  script.caller = Fiber::Current();
  if (!script.caller) script.caller = Fiber::ConvertCurrentThread();
#endif
  Script* parent = current_script;
  current_script = &script;
  script.result = {};
  Fiber::SwitchTo(script.fiber);
  current_script = parent;
  const auto result = script.result;
  if (script.destroy_after_switch || result.finished) scripts.erase(key);
  return result;
}
}

ScriptResult StartScript(PPCContext& context, uint8_t* base, uint32_t key, PPCFunc* entry) {
  auto next = std::make_unique<Script>();
  next->context = &context;
  next->base = base;
  next->entry = entry;
  next->fiber = Fiber::Create(256 * 1024, RunScript, next.get());
  auto& slot = scripts[key];
  if (slot && slot.get() == current_script) std::abort();
  slot = std::move(next);
  return SwitchToScript(key, *slot);
}

ScriptResult ResumeScript(uint32_t key) {
  auto position = scripts.find(key);
  if (position == scripts.end()) {
    REXLOG_ERROR("CoD3 script resume has no suspended fiber for {:08X}", key);
    return {};
  }
  return SwitchToScript(key, *position->second);
}

bool YieldScript(uint32_t address, int value) {
  if (!current_script || address != kSchedulerJumpBuffer) return false;
  Script& script = *current_script;
  script.result.jump_address = address;
  script.result.jump_value = value;
  Fiber::SwitchTo(script.caller);
  return true;
}

void DestroyScript(uint32_t key) {
  auto position = scripts.find(key);
  if (position == scripts.end()) return;
  if (position->second.get() == current_script) {
    position->second->destroy_after_switch = true;
    return;
  }
  scripts.erase(position);
}
}
