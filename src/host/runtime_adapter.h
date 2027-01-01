#pragma once

// Selects the exact host build by process image identity and prepares its
// startup environment. Returns true when that environment is active.
bool StartRuntimeAdapter() noexcept;
bool RuntimeAdapterActive() noexcept;
