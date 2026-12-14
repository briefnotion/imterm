// A small ImGui program that runs in two ways with no change: in an imterm console it is drawn by imterm (imterm_remote), anywhere else it opens
//  its own window.  Build:  tools/build_demo.sh   (then run tools/imgui_demo from an imterm console, and from any other terminal)
//
//      imgui_demo            the demo
//      imgui_demo --window   a window of its own, even inside imterm
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_imterm.h"
#include <GLFW/glfw3.h>

namespace
{

struct DEMO
{
  int PRESSES = 0;
  float SLIDER = 0.5f;
  bool CHECK = true;
  bool ANIMATE = false;
  bool SHOW_IMGUI_DEMO = false;
  ImVec4 COLOR = ImVec4(0.2f, 0.6f, 1.0f, 1.0f);
  char TEXT[128] = "type here";
  std::vector<std::string> LOG;
  std::vector<float> HISTORY = std::vector<float>(120, 0.0f);
  float PHASE = 0.0f;
  bool INSIDE = false;
  ImTextureID IMAGE = (ImTextureID)(uintptr_t)0;      // a picture made in the program (see make_picture)
};

// A 96 x 64 picture made here: a gradient with a chequer, to see that pictures cross as well as letters.
std::vector<unsigned char> make_picture()
{
  std::vector<unsigned char> rgba(96 * 64 * 4);
  for (int y = 0; y < 64; y++)
  {
    for (int x = 0; x < 96; x++)
    {
      const bool chequer = ((x / 8) + (y / 8)) % 2 == 0;
      unsigned char *p = &rgba[((size_t)y * 96 + (size_t)x) * 4];
      p[0] = (unsigned char)(x * 255 / 95);
      p[1] = (unsigned char)(y * 255 / 63);
      p[2] = chequer ? 220 : 60;
      p[3] = 255;
    }
  }
  return rgba;
}

// One frame of the program's windows.  Both ways of running call this.
void windows(DEMO &Demo)
{
  ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(520, 420), ImGuiCond_FirstUseEver);
  ImGui::Begin("imterm layer demo");

  ImGui::Text("Drawn by %s", Demo.INSIDE ? "imterm (the program runs where it was started)" : "its own window");
  const std::time_t now = std::time(nullptr);
  char clock[32];
  std::strftime(clock, sizeof clock, "%H:%M:%S", std::localtime(&now));
  ImGui::Text("The time is %s", clock);
  ImGui::Separator();

  if (ImGui::Button("Press me"))
  {
    Demo.PRESSES++;
    Demo.LOG.push_back("pressed " + std::to_string(Demo.PRESSES));
    if (Demo.LOG.size() > 6)
    {
      Demo.LOG.erase(Demo.LOG.begin());
    }
  }
  ImGui::SameLine();
  ImGui::Text("pressed %d times", Demo.PRESSES);

  ImGui::SliderFloat("a slider", &Demo.SLIDER, 0.0f, 1.0f);
  ImGui::ProgressBar(Demo.SLIDER, ImVec2(-FLT_MIN, 0));
  ImGui::Checkbox("a check box", &Demo.CHECK);
  ImGui::ColorEdit3("a colour", &Demo.COLOR.x);
  ImGui::InputText("some text", Demo.TEXT, sizeof Demo.TEXT);
  ImGui::Checkbox("animate (sends a frame every time)", &Demo.ANIMATE);
  ImGui::Checkbox("show ImGui's own demo window", &Demo.SHOW_IMGUI_DEMO);

  if (Demo.ANIMATE)
  {
    Demo.PHASE += ImGui::GetIO().DeltaTime * 3.0f;
    Demo.HISTORY.erase(Demo.HISTORY.begin());
    Demo.HISTORY.push_back(std::sin(Demo.PHASE) * 0.5f + 0.5f);
  }
  ImGui::Image(Demo.IMAGE, ImVec2(96, 64));
  ImGui::SameLine();
  ImGui::TextUnformatted("a picture, made in the program");
  ImGui::PlotLines("a plot", Demo.HISTORY.data(), (int)Demo.HISTORY.size(), 0, nullptr, 0.0f, 1.0f, ImVec2(0, 60));

  // The console's theme for the app's own drawing: one swatch for each role of a few base colours, as the host has them now (they fade with it).
  //  The same call in its own window gives rasfled's normal colours.
  ImGui::SeparatorText(ImGui_ImplImterm_ThemeReceived() ? "colours from the console's theme" : "colours (no theme from a console: the defaults)");
  {
    using namespace imterm_theme;
    const THEME &theme = ImGui_ImplImterm_Theme();
    static const int BASES[] = {BASE_WHITE, BASE_RED, BASE_ORANGE, BASE_YELLOW, BASE_GREEN, BASE_CYAN, BASE_BLUE, BASE_PURPLE};
    for (int base : BASES)
    {
      for (int role = ROLE_BACKGROUND; role <= ROLE_ACTIVE; role++)
      {
        if (role == ROLE_STANDARD_V)
        {
          continue;
        }
        ImGui::PushID(base * 16 + role);
        ImGui::ColorButton("##swatch", ImColor(theme.color(base, role)), ImGuiColorEditFlags_AlphaPreview | ImGuiColorEditFlags_NoTooltip, ImVec2(22, 14));
        ImGui::PopID();
        ImGui::SameLine(0.0f, 2.0f);
      }
      ImGui::NewLine();
    }
  }

  ImGui::SeparatorText("what it did");
  for (const std::string &line : Demo.LOG)
  {
    ImGui::TextUnformatted(line.c_str());
  }
  ImGui::End();

  if (Demo.SHOW_IMGUI_DEMO)
  {
    ImGui::ShowDemoWindow(&Demo.SHOW_IMGUI_DEMO);
  }
}

int run_inside(DEMO &Demo)
{
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.Fonts->AddFontDefault();
  ImGui::StyleColorsDark();
  ImGui_ImplImterm_SetClearColor(IM_COL32(12, 14, 20, 255));
  if (ImGui_ImplImterm_Init() == false)
  {
    ImGui::DestroyContext();
    return 1;
  }
  Demo.INSIDE = true;
  {
    const std::vector<unsigned char> rgba = make_picture();
    Demo.IMAGE = ImGui_ImplImterm_CreateTexture(rgba.data(), 96, 64);
  }

  while (ImGui_ImplImterm_QuitRequested() == false)
  {
    ImGui_ImplImterm_NewFrame();
    ImGui::NewFrame();
    windows(Demo);
    ImGui::Render();
    ImGui_ImplImterm_RenderDrawData(ImGui::GetDrawData());
    ImGui_ImplImterm_WaitEvent(Demo.ANIMATE ? 16 : 200);
  }

  ImGui_ImplImterm_Shutdown();
  ImGui::DestroyContext();
  return 0;
}

int run_window(DEMO &Demo)
{
  if (glfwInit() == 0)
  {
    std::fprintf(stderr, "imgui_demo: no window could be opened (and this is not an imterm console)\n");
    return 1;
  }
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
  GLFWwindow *window = glfwCreateWindow(900, 600, "imterm layer demo", nullptr, nullptr);
  if (window == nullptr)
  {
    std::fprintf(stderr, "imgui_demo: no window could be opened\n");
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);

  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  ImGui::StyleColorsDark();
  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 130");
  {
    const std::vector<unsigned char> rgba = make_picture();
    GLuint name = 0;
    glGenTextures(1, &name);
    glBindTexture(GL_TEXTURE_2D, name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 96, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    Demo.IMAGE = (ImTextureID)(uintptr_t)name;
  }

  while (glfwWindowShouldClose(window) == 0)
  {
    glfwPollEvents();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    windows(Demo);
    ImGui::Render();
    int w = 0;
    int h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    glViewport(0, 0, w, h);
    glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);
  }

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}

}  // namespace

int main(int argc, char **argv)
{
  bool want_window = false;
  for (int i = 1; i < argc; i++)
  {
    if (std::strcmp(argv[i], "--window") == 0)
    {
      want_window = true;
    }
    else if (std::strcmp(argv[i], "--no-theme") == 0)
    {
      ImGui_ImplImterm_ApplyTheme(false);           // (keeps its own style; the console then recolours it in corpo mode)
    }
  }

  DEMO demo;
  if (want_window == false && ImGui_ImplImterm_Detect())
  {
    const int result = run_inside(demo);
    if (result == 0)
    {
      return 0;
    }
  }
  return run_window(demo);
}
