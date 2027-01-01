#pragma once

// Keeps the current process image available for the adapter's validated code hooks.
bool PrepareExecutableImage() noexcept;
bool ExecutableImageReady() noexcept;
bool FinishExecutableImage() noexcept;
void AbandonExecutableImage() noexcept;
