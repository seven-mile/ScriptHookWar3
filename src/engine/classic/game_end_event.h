#pragma once

// Host cleanup only. The JASS manager has already been destroyed.
void CallGameEndHandlers();
size_t RegisterGameEndEvent(std::function<void()> const &event);
void UnregisterGameEndEvent(size_t id);
void RegisterOnlyNextGameEndEvent(std::function<void()> const& event);
