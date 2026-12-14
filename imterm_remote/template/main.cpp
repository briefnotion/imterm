// A starting point for an ImGui program that runs in an imterm console (or in rasfled's), and in a window of its own anywhere else.  Copy this
//  folder, rename things, and put your program in frame().  What to do and not to do is in ../STANDARD.md.
//
//      myapp              inside an imterm console it is drawn there; anywhere else it opens a window
//      myapp --window     a window of its own, even inside imterm
//      myapp --no-aa      lines without antialiasing: half the points to send, for a slow link
#include <cstdio>
#include <cstring>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_imterm.h"
#include <GLFW/glfw3.h>

namespace
{

// The pixel size of the font made below (AddFontDefault is 13).  The host's text size is applied as a scale of this; see the style hook.
const float FONT_PIXELS = 13.0f;

// The backdrop behind your windows: a look, so it goes through ink().  Both ways of running use it, so the program looks alike in both.
const ImU32 COLOUR_BACKDROP = IM_COL32(13, 15, 20, 255);

struct OPTIONS
{
  bool WINDOW = false;               // --window: a window of its own, even inside imterm
  bool NO_AA = false;                // --no-aa: no antialiasing
};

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

// The program's font, made once, before the host has said anything.  Replace this with your own typeface if you have one (FONT_PIXELS is its size).
//  With ImGui 1.92 or newer use the scalable built-in font: AddFontDefault() chooses between a bitmap and a scalable font from the size at this moment,
//  and complains when the host's text size (below) later changes the size.
void load_font(ImGuiIO &Io)
{
#if IMGUI_VERSION_NUM >= 19200
  Io.Fonts->AddFontDefaultVector();
#else
  Io.Fonts->AddFontDefault();
#endif
}

// The options that belong to the style.  In a console this is the style hook (it runs after each time the theme sets the style); in a window
//  it is called once.  Add yours here.
void own_style(ImGuiStyle &Style, const OPTIONS &Options)
{
  if (Options.NO_AA)
  {
    Style.AntiAliasedLines = Style.AntiAliasedLinesUseTex = Style.AntiAliasedFill = false;
  }
#if IMGUI_VERSION_NUM >= 19200
  // The host's text size, as a scale of this program's font (0: the host gave none).  Older ImGui makes its font once, before the host has said
  //  anything, so it keeps its own size.
  const float host_pixels = ImGui_ImplImterm_Theme().FONT_SIZE;
  if (host_pixels >= 8.0f && host_pixels <= 64.0f)
  {
    Style.FontScaleMain = host_pixels / FONT_PIXELS;
  }
#endif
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

int run_inside(APP &App, const OPTIONS &Options)
{
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  load_font(io);
  ImGui::StyleColorsDark();                         // (the console's theme replaces the colours and sizes of this as soon as it comes)
  ImGui_ImplImterm_SetStyleHook([&Options](ImGuiStyle &Style) { own_style(Style, Options); });   // (the options that belong to the style, kept through each theme)
  if (ImGui_ImplImterm_Init() == false)
  {
    ImGui::DestroyContext();
    return 1;
  }
  while (ImGui_ImplImterm_QuitRequested() == false && App.QUIT == false)
  {
    ImGui_ImplImterm_NewFrame();
    ImGui_ImplImterm_SetClearColor(ink(COLOUR_BACKDROP));     // (follows the screen's colours, corpo mode included)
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

int run_window(APP &App, const OPTIONS &Options)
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
  load_font(ImGui::GetIO());
  ImGui::StyleColorsDark();
  own_style(ImGui::GetStyle(), Options);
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
    const ImVec4 backdrop = ImGui::ColorConvertU32ToFloat4(COLOUR_BACKDROP);
    glClearColor(backdrop.x, backdrop.y, backdrop.z, 1.0f);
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
  OPTIONS options;
  for (int i = 1; i < argc; i++)
  {
    if (std::strcmp(argv[i], "--window") == 0)
    {
      options.WINDOW = true;
    }
    else if (std::strcmp(argv[i], "--no-aa") == 0)
    {
      options.NO_AA = true;
    }
    else
    {
      std::printf("myapp [--window] [--no-aa]\n  --window  a window of its own, even inside an imterm console\n  --no-aa   lines without antialiasing (for a slow link)\n");
      return std::strcmp(argv[i], "--help") == 0 ? 0 : 2;
    }
  }
  APP app;
  if (options.WINDOW == false && ImGui_ImplImterm_Detect())
  {
    if (run_inside(app, options) == 0)
    {
      return 0;
    }
  }
  return run_window(app, options);
}
