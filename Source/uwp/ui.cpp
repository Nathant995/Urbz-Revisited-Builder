#if defined(XBE_UWP)
#include <imgui.h>
namespace uwp {
void BeginUI(){
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
}
}
#endif
