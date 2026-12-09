#pragma once

namespace memguard::platform::testing {

using FaultRegistryUpdateHook = void (*)(void*) noexcept;

void set_fault_registry_update_hook(FaultRegistryUpdateHook hook, void* context) noexcept;

} // namespace memguard::platform::testing
