#pragma once
#include "core/guards/env.hpp"

#include <windows.h>

namespace render::d3d12 {

inline constexpr const char *HOOKS_ENV = "SWOFTY_D3D12_HOOKS";

// SWOFTY_D3D12_HOOKS=0 or off: the core installs none of its D3D12 and DXGI hooks and makes no probe device.
inline bool hooks_off()
{
    char v[16] = {};
    DWORD n = GetEnvironmentVariableA(HOOKS_ENV, v, sizeof v);
    return n && n < sizeof v && swofty_core::guards::switch_off(v);
}

}
