#pragma once

// Internal registration gates derived from the selected ABI, not a Mod permission list.
struct SessionFeatures {
  bool instances, selection, ui, objects, scripts;
};
SessionFeatures SessionSupport();
bool StartAdapter();
void SessionTrace(const char* message);
