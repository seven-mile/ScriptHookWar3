#pragma once

// Installs the runtime adapter for the exact host build selected by the
// process image identity. Returns true when the adapter remains active.
bool StartRuntimeAdapter() noexcept;
bool RuntimeAdapterActive() noexcept;
