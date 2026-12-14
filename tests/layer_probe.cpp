// A small ImGui app for the headless test of the ImGui layer: run in an imterm console, it draws a window with a button and a text box, and
//  writes down (to the file named on its command line) what reached it.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "imgui.h"
#include "imgui_impl_imterm.h"

int main(int argc, char **argv)
{
  if (argc < 2)
  {
    return 2;
  }
  FILE *log = std::fopen(argv[1], "w");
  if (log == nullptr)
  {
    return 2;
  }
  std::setvbuf(log, nullptr, _IOLBF, 0);

  if (ImGui_ImplImterm_Detect() == false)
  {
    std::fprintf(log, "not inside imterm\n");
    return 3;
  }

  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.Fonts->AddFontDefault();
  ImGui_ImplImterm_ClaimVerticalDrags(argc > 2);
  ImGui_ImplImterm_SetStyleHook([](ImGuiStyle &Style) { Style.TabBorderSize = 9.0f; });     // (the app's own last word on its style)
  if (std::getenv("PROBE_NOTHEME") != nullptr)
  {
    ImGui_ImplImterm_ApplyTheme(false);                       // (an app that keeps its own style)
  }
  if (ImGui_ImplImterm_Init() == false)
  {
    std::fprintf(log, "init failed\n");
    return 4;
  }
  std::fprintf(log, "started\n");

  unsigned char picture[16 * 16 * 4];
  for (int i = 0; i < 16 * 16; i++)
  {
    picture[i * 4] = (unsigned char)(i * 3);
    picture[i * 4 + 1] = (unsigned char)(255 - i);
    picture[i * 4 + 2] = 128;
    picture[i * 4 + 3] = 255;
  }
  const ImTextureID image = ImGui_ImplImterm_CreateTexture(picture, 16, 16);

  int presses = 0;
  char text[64] = "";
  int last_w = 0;
  int last_h = 0;
  bool was_active = false;
  uint32_t themes_seen = 0;
  while (ImGui_ImplImterm_QuitRequested() == false)
  {
    ImGui_ImplImterm_NewFrame();
    ImGui::NewFrame();

    if ((int)io.DisplaySize.x != last_w || (int)io.DisplaySize.y != last_h)
    {
      last_w = (int)io.DisplaySize.x;
      last_h = (int)io.DisplaySize.y;
      std::fprintf(log, "size %dx%d\n", last_w, last_h);
    }

    if (ImGui_ImplImterm_ThemeChanges() != themes_seen)       // (what the console's theme did: the style it set, and the table for drawing)
    {
      themes_seen = ImGui_ImplImterm_ThemeChanges();
      std::fprintf(log, "theme %u rounding=%.1f button=%08X standard=%08X hook=%.1f\n", (unsigned)themes_seen, (double)ImGui::GetStyle().FrameRounding,
                   (unsigned)ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_Button]),
                   (unsigned)ImGui_ImplImterm_Theme().color(imterm_theme::BASE_BLUE, imterm_theme::ROLE_STANDARD), (double)ImGui::GetStyle().TabBorderSize);
    }

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(400, 240));
    ImGui::Begin("probe", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::SetCursorScreenPos(ImVec2(40, 40));
    if (ImGui::Button("Press", ImVec2(120, 30)))
    {
      presses++;
      std::fprintf(log, "button %d\n", presses);
    }
    if (ImGui::IsItemActive() != was_active)                  // (held down, as far as the app knows)
    {
      was_active = ImGui::IsItemActive();
      std::fprintf(log, was_active ? "button held\n" : "button let go\n");
    }
    ImGui::SetCursorScreenPos(ImVec2(40, 90));
    ImGui::SetNextItemWidth(200);
    if (ImGui::InputText("##text", text, sizeof text))
    {
      std::fprintf(log, "text %s\n", text);
    }
    ImGui::SetCursorScreenPos(ImVec2(40, 130));
    ImGui::Text("presses: %d", presses);
    ImGui::SetCursorScreenPos(ImVec2(300, 40));
    ImGui::Image(image, ImVec2(64, 64));
    if (io.MouseWheel != 0.0f)
    {
      std::fprintf(log, "wheel %.2f\n", (double)io.MouseWheel);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F5, false))
    {
      std::fprintf(log, "key F5\n");
    }
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) && ImGui::GetIO().KeyCtrl)
    {
      std::fprintf(log, "key ctrl+right\n");
    }
    ImGui::End();

    ImGui::Render();
    ImGui_ImplImterm_RenderDrawData(ImGui::GetDrawData());
    ImGui_ImplImterm_WaitEvent(16);
  }

  std::fprintf(log, "bye\n");
  ImGui_ImplImterm_Shutdown();
  ImGui::DestroyContext();
  return 0;
}
