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

  void syncInputText(const char* name, std::string_view value) {
    // Only reload when the caller replaced the active text
    // between frames (e.g. history), preserving native editing otherwise.
    auto id = ImGui::GetID(name);
    if (auto* state = ImGui::GetInputTextState(id); state && ImGui::GetActiveID() == id &&
        std::string_view(state->TextA.Data, state->TextLen) != value)
      state->ReloadUserBufAndMoveToEnd();
  }
}
