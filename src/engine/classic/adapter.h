#pragma once

struct SessionFeatures {
  bool instances, selection, ui, objects, scripts;
};
SessionFeatures SessionSupport();
bool StartAdapter();
void SessionTrace(const char* message);
