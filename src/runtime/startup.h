#pragma once

// Installs process-wide startup handling before engine adapters are matched.
// It returns true when this process contains the supported Reforged build and
// the startup environment is resident for the process lifetime.
bool PrepareStartupEnvironment() noexcept;
bool StartupEnvironmentActive() noexcept;
