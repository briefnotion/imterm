// A starting point for an ImGui program that runs in an imterm console (or in rasfled's), and in a window of its own anywhere else.  Copy this
//  folder, rename things, and put your program in frame().  What to do and not to do is in ../STANDARD.md.
//
//      myapp              inside an imterm console it is drawn there; anywhere else it opens a window
//      myapp --window     a window of its own, even inside imterm
#include <cstdio>
#include <cstring>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_imterm.h"
#include <GLFW/glfw3.h>

namespace
{

struct APP
{
  int PRESSES = 0;
  bool QUIT = false;
  bool ANIMATING = false;            // true while something moves: the loop then runs at the screen's rate, otherwise it sleeps
};

// A colour of your own drawing as the screen you run in has it now (the console's theme, corpo mode and its fade included; the colour itself
//  when there is no console).  Use it for the colours that are looks (a map's land and water); not for colours that mean something (a scale of rain).
ImU32 ink(ImU32 Color)
{
  return ImGui_ImplImterm_Theme().corpo_colour(Color);
}

// One frame of the program.  Both ways of running call this.  Stock ImGui widgets already have the screen's look: do not set their colours.
void frame(APP &App)
{
  ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
  ImGui::Begin("myapp");
  ImGui::Text("Hello.  Pressed %d times.", App.PRESSES);
  if (ImGui::Button("Press me"))
  {
    App.PRESSES++;
  }
  ImGui::SameLine();
  if (ImGui::Button("Quit"))
  {
    App.QUIT = true;
  }

  // Your own drawing: a colour by role from the theme (here the standard colour of blue, as the host's buttons are), or your own colour through ink().
  const imterm_theme::THEME &theme = ImGui_ImplImterm_Theme();
  ImDrawList *list = ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  list->AddRectFilled(at, ImVec2(at.x + 120, at.y + 20), theme.color(imterm_theme::BASE_BLUE, imterm_theme::ROLE_STANDARD), 4.0f);
  list->AddRectFilled(ImVec2(at.x + 130, at.y), ImVec2(at.x + 250, at.y + 20), ink(IM_COL32(200, 150, 40, 255)), 4.0f);
  ImGui::Dummy(ImVec2(250, 24));
  ImGui::End();
}

int run_inside(APP &App)
{
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.Fonts->AddFontDefault();                       // your own font here, if you have one
  ImGui::StyleColorsDark();                         // (the console's theme replaces the colours and sizes of this as soon as it comes)
  // If your program has options that belong to the style (a "no antialiasing" switch), say so here: it runs after each time the theme sets the style.
  //   ImGui_ImplImterm_SetStyleHook([](ImGuiStyle &Style) { Style.AntiAliasedLines = false; });
  if (ImGui_ImplImterm_Init() == false)
  {
    ImGui::DestroyContext();
    return 1;
  }
  while (ImGui_ImplImterm_QuitRequested() == false && App.QUIT == false)
  {
    ImGui_ImplImterm_NewFrame();
    ImGui::NewFrame();
    frame(App);
    ImGui::Render();
    ImGui_ImplImterm_RenderDrawData(ImGui::GetDrawData());
    ImGui_ImplImterm_WaitEvent(App.ANIMATING ? 16 : 200);
  }
  ImGui_ImplImterm_Shutdown();
  ImGui::DestroyContext();
  return 0;
}

int run_window(APP &App)
{
  if (glfwInit() == 0)
  {
    std::fprintf(stderr, "myapp: no window could be opened (and this is not an imterm console)\n");
    return 1;
  }
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
  GLFWwindow *window = glfwCreateWindow(900, 600, "myapp", nullptr, nullptr);
  if (window == nullptr)
  {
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
  while (glfwWindowShouldClose(window) == 0 && App.QUIT == false)
  {
    glfwPollEvents();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    frame(App);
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

}   // namespace

int main(int argc, char **argv)
{
  bool want_window = false;
  for (int i = 1; i < argc; i++)
  {
    want_window = want_window || std::strcmp(argv[i], "--window") == 0;
  }
  APP app;
  if (want_window == false && ImGui_ImplImterm_Detect())
  {
    if (run_inside(app) == 0)
    {
      return 0;
    }
  }
  return run_window(app);
}
