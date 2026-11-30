#include <rex/platform/dynlib.h>

// Each level's symbols are prefixed by the template's prelink_module.py.
// Guest dispatch entries are installed when the game activates the overlay.
#define COD3_LEVEL(name) \
  extern "C" void cod3_##name##_ReXModule_Register(void*); \
  extern "C" const void* cod3_##name##_ReXModule_GetImageInfo();
#include "levels.inc"
#undef COD3_LEVEL

namespace {
const bool registered = [] {
#define COD3_LEVEL(name) \
  { \
    static const rex::platform::StaticSymbol symbols[] = { \
        {"ReXModule_Register", reinterpret_cast<void*>(&cod3_##name##_ReXModule_Register)}, \
        {"ReXModule_GetImageInfo", reinterpret_cast<void*>(&cod3_##name##_ReXModule_GetImageInfo)}, \
    }; \
    rex::platform::RegisterStaticLibrary("cod3_" #name, symbols, 2); \
  }
#include "levels.inc"
#undef COD3_LEVEL
  return true;
}();
}
