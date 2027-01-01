#include "ui/frame.h"
#include <imgui_internal.h>

namespace ui {
  void Frame::start() {
    pending.clear();
    requests.clear();
    nextOwner.clear();
    nextTitle.clear();
    nextEditing = false;
    if (blur) {
      ImGui::ClearActiveID();
      blur = false;
    }
    ImGui::NewFrame();
  }
}
