// ***************************************************************************************
//  imterm : a terminal emulator drawn with Dear ImGui.
//
//  One window, up to nine consoles in tabs.  The terminal itself (terminal.cpp, regis_plot.h, regis_draw.h)
//  and its ImGui widget (widgets_terminal.cpp) come from rasfled2 and are kept in the same
//  structure, so that when imterm is good it can go back into rasfled.
//  What is new here is only this file: the window, the fonts and the frame loop.
// ***************************************************************************************

#include <cstdio>
#include <cstdlib>
#include <cfloat>
#include <atomic>
#include <chrono>
#include <thread>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include <string>

#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_internal.h"      // (the input queue, for the frame pacing)
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "system.h"
#include "screen4.h"
#include "screen4_helper.h"
#include "widgets_terminal.h"
#include "command_line.h"
#include "theme_build.h"
#include "settings.h"
#include "font_files.h"

#ifdef _WIN32
// (After everything of ours: windows.h defines upper case names such as TEXT and ERROR that members of ours use.  GLFW has defined
//  APIENTRY by now, in its own way.)
#ifdef APIENTRY
#undef APIENTRY
#endif
#include <windows.h>
#include <shellapi.h>
// (Not <dwmapi.h>: it pulls in rpcndr.h, which defines "byte", and that clashes with std::byte under "using namespace std".  The one
//  function wanted is declared here; it is in dwmapi.lib.)
extern "C" __declspec(dllimport) HRESULT __stdcall DwmSetWindowAttribute(HWND Window, DWORD Attribute, LPCVOID Value, DWORD Size);
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>      // (glfwGetWin32Window)

// The title bar is Windows' own, not ours.  Follow the user's app theme (Settings > Personalization > Colors), as Calculator does: a dark
// bar when apps are dark.  (Read once, at start.)
static void match_title_bar_to_windows_theme(GLFWwindow *Window)
{
  DWORD light = 1;
  DWORD size = sizeof(light);
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
                   RRF_RT_REG_DWORD, nullptr, &light, &size) != ERROR_SUCCESS)
  {
    return;       // (no setting: leave Windows' default)
  }
  const HWND hwnd = glfwGetWin32Window(Window);
  if (hwnd == nullptr)
  {
    return;
  }
  const BOOL dark = (light == 0) ? TRUE : FALSE;
  // 20 is DWMWA_USE_IMMERSIVE_DARK_MODE (Windows 10 20H1 and later, and 11); builds before that used 19.
  if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark))))
  {
    DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
  }
}
#endif

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F       // (OpenGL 1.2: Windows' gl.h is 1.1)
#endif

static const float CONSOLE_FONT_SIZE = 18.0f;

static void glfw_error_callback(int error, const char *description)
{
  fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

// IMTERM_CORPO: a color name or RRGGBB.  Anything else leaves the theme as it was.
static void corpo_theme_from_name(system_data &sdSysData, const std::string &Name)
{
  static const struct { const char *NAME; int NUMBER; } names[] =
  {
    {"white", RAS_WHITE}, {"grey", RAS_GREY}, {"red", RAS_RED}, {"orange", RAS_ORANGE}, {"yellow", RAS_YELLOW},
    {"green", RAS_GREEN}, {"cyan", RAS_CYAN}, {"blue", RAS_BLUE}, {"purple", RAS_PURPLE}, {"pink", RAS_PINK},
  };

  COLOR_COMBOS &colors = sdSysData.PANEL_CONTROL.COLOR_SELECT;
  for (const auto &entry : names)
  {
    if (Name == entry.NAME)
    {
      colors.void_color_set(sdSysData.PROGRAM_TIME.current_frame_time(), entry.NUMBER);
      return;
    }
  }

  const std::string hex = (!Name.empty() && Name[0] == '#') ? Name.substr(1) : Name;
  if (hex.size() == 6 && hex.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos)
  {
    const long value = std::strtol(hex.c_str(), nullptr, 16);
    colors.void_color_set(sdSysData.PROGRAM_TIME.current_frame_time(),
                          (float)((value >> 16) & 0xFF) / 255.0f, (float)((value >> 8) & 0xFF) / 255.0f, (float)(value & 0xFF) / 255.0f, 1.0f);
  }
}

// The Theme window: the colors corpo mode uses, as buttons in their own colors (rasfled's Running Color window, with only the choosing).
static void draw_theme_window(system_data &sdSysData, bool &Open)
{
  static const struct { const char *LABEL; int COLOR; } choices[] =
  {
    {"Red", RAS_RED}, {"Green", RAS_GREEN}, {"Blue", RAS_BLUE}, {"Purple", RAS_PURPLE}, {"Yellow", RAS_YELLOW},
    {"Cyan", RAS_CYAN}, {"Orange", RAS_ORANGE}, {"Pink", RAS_PINK}, {"White", RAS_WHITE}, {"Grey", RAS_GREY},
  };
  const ImVec2 button(120.0f, 75.0f);
  const imterm_theme::THEME own = imterm_theme::default_theme();      // (the colors as they are in normal mode: in corpo mode every button would be the theme color)

  COLOR_COMBOS &colors = sdSysData.PANEL_CONTROL.COLOR_SELECT;
  ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (ImGui::Begin("Theme", &Open, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoCollapse))
  {
    int shown = 0;
    for (const auto &choice : choices)
    {
      if (shown % 2 == 1)
      {
        ImGui::SameLine();
      }
      shown++;
      ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(own.color(choice.COLOR, imterm_theme::ROLE_STANDARD)));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(own.color(choice.COLOR, imterm_theme::ROLE_HOVERED)));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::ColorConvertU32ToFloat4(own.color(choice.COLOR, imterm_theme::ROLE_ACTIVE)));
      if (ImGui::Button(choice.LABEL, button))
      {
        colors.void_color_set(sdSysData.PROGRAM_TIME.current_frame_time(), choice.COLOR);     // (corpo mode's color; running colors fade to it)
        Open = false;
      }
      ImGui::PopStyleColor(3);
    }
  }
  ImGui::End();
}

// The Settings window (settings.h): the size of the text, scrollbars and buttons, and the room between things, for imterm and the apps in it.
//  Changes show at once.  Save keeps them in the file; closing the window without saving puts back what was kept.
struct SETTINGS_WINDOW
{
  bool OPEN = false;
  imterm_settings::SETTINGS LIVE;       // what the screen has now
  imterm_settings::SETTINGS SAVED;      // what the file has (or what there is when the user has chosen nothing)
  std::string PATH;                     // the file
  std::string NOTE;                     // what happened last (saved, could not save)
  bool APPLY = false;                   // LIVE has changed: the main loop applies it before the next frame
};

static void draw_settings_window(SETTINGS_WINDOW &W, bool &Theme_Window_Open)
{
  using namespace imterm_settings;
  ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  bool open = true;
  if (ImGui::Begin("Settings", &open, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                      ImGuiWindowFlags_NoCollapse))
  {
    const float unit = ImGui::GetFontSize();
    const bool dirty = W.LIVE != W.SAVED;

    ImGui::TextUnformatted("Look for a screen with:");
    const struct { const char *LABEL; const char *NAME; } presets[] = {{"Touch", "touch"}, {"Mouse and keyboard", "mouse"}};
    for (int i = 0; i < 2; i++)
    {
      const bool chosen = W.LIVE.PRESET == presets[i].NAME;
      if (i > 0)
      {
        ImGui::SameLine();
      }
      if (chosen)
      {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      }
      if (ImGui::Button(presets[i].LABEL, ImVec2(unit * 11.0f, unit * 2.2f)))
      {
        W.LIVE = preset(presets[i].NAME);
        W.APPLY = true;
      }
      if (chosen)
      {
        ImGui::PopStyleColor();
      }
    }
    ImGui::Spacing();

    SETTINGS edit = W.LIVE;
    ImGui::PushItemWidth(unit * 14.0f);
    ImGui::SliderFloat("Text size", &edit.TEXT, TEXT_MIN, TEXT_MAX, "%.0f px");
    ImGui::SliderFloat("Scrollbar width", &edit.SCROLLBAR, SCROLLBAR_MIN, SCROLLBAR_MAX, "%.0f px");
    char button_text[48];
    snprintf(button_text, sizeof(button_text), "%.1f x text (%d px)", (double)edit.BUTTON, (int)edit.button_height());
    ImGui::SliderFloat("Button height", &edit.BUTTON, BUTTON_MIN, BUTTON_MAX, button_text);
    ImGui::SliderFloat("Space between", &edit.SPACING, SPACING_MIN, SPACING_MAX, "%.2f");
    ImGui::PopItemWidth();
    edit.TEXT = std::round(edit.TEXT);
    edit.SCROLLBAR = std::round(edit.SCROLLBAR);
    edit.BUTTON = std::round(edit.BUTTON * 10.0f) / 10.0f;
    edit.SPACING = std::round(edit.SPACING * 100.0f) / 100.0f;
    if (edit.TEXT != W.LIVE.TEXT || edit.SCROLLBAR != W.LIVE.SCROLLBAR || edit.BUTTON != W.LIVE.BUTTON || edit.SPACING != W.LIVE.SPACING)
    {
      edit.PRESET = preset_of(edit);
      W.LIVE = clamped(edit);
      W.APPLY = true;
    }
    ImGui::Spacing();

    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button("Save", ImVec2(unit * 6.0f, unit * 2.2f)))
    {
      std::string why;
      if (save(W.PATH, W.LIVE, &why))
      {
        W.SAVED = W.LIVE;
        W.NOTE = "Saved.";
      }
      else
      {
        W.NOTE = "Not saved: " + why;
      }
    }
    ImGui::SameLine();
    if (ImGui::Button("Revert", ImVec2(unit * 6.0f, unit * 2.2f)))
    {
      W.LIVE = W.SAVED;
      W.APPLY = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Defaults", ImVec2(unit * 6.0f, unit * 2.2f)))
    {
      W.LIVE = platform_default();
      W.APPLY = true;
    }
    if (ImGui::Button("Corpo colours...", ImVec2(unit * 11.0f, unit * 2.2f)))
    {
      Theme_Window_Open = true;
    }

    ImGui::Spacing();
    ImGui::TextDisabled("%s", dirty ? "Not saved yet: Save keeps it for next time." : (W.NOTE.empty() ? "As kept." : W.NOTE.c_str()));
    if (W.PATH.empty() == false)
    {
      ImGui::TextDisabled("%s", W.PATH.c_str());
    }
  }
  ImGui::End();

  if (open == false)
  {
    W.OPEN = false;
    if (W.LIVE != W.SAVED)          // (closed without saving: what was kept comes back)
    {
      W.LIVE = W.SAVED;
      W.APPLY = true;
    }
  }
}

static const ImWchar glyph_ranges[] =
{
  0x0020, 0x00FF,       // Basic Latin
  0x2000, 0x206F,       // General Punctuation
  0x2190, 0x21FF,       // Arrows
  0x2200, 0x22FF,       // Mathematical Operators
  0x2300, 0x23FF,       // Miscellaneous Technical
  0x2500, 0x257F,       // Box Drawing
  0x2580, 0x25FF,       // Block Elements + Geometric Shapes
  0x2800, 0x28FF,       // Braille Patterns
  0x2B00, 0x2BFF,       // Miscellaneous Symbols and Arrows
  0x0370, 0x03FF,       // Greek
  0,
};


// Half-width katakana (vtshow's matrix scene, many Japanese terminal programs).  DejaVu Sans Mono has none; Noto Sans CJK does, and
//  draws them half an em wide, so they are widened to the width of one cell like the symbols.
static const ImWchar halfwidth_ranges[] =
{
  0xFF61, 0xFF9F,
  0,
};

// The file is read once and shared by every console font that merges from it (it is about 20 MB).
static const std::vector<char>& cjk_font_data()
{
  static std::vector<char> data;
  static bool tried = false;
  if (!tried)
  {
    tried = true;
    std::ifstream file(font_file_path(FONT_FILE::CJK), std::ios::binary);
    if (file)
    {
      data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    else
    {
      fprintf(stderr, "[Warning] NotoSansCJK-Regular.ttc not found.  Used for half-width katakana.\n");
    }
  }
  return data;
}

// Merge the fallback glyphs into a console font: symbols (Noto Symbols 2) and half-width katakana (Noto Sans CJK), each forced to the
//  width of one cell.
static void merge_console_fallbacks(ImGuiIO &io, ImFont *Console, float Size)
{
#if IMGUI_VERSION_NUM < 19200
  io.Fonts->Build();    // The width of "A" is needed below.
#endif
  const float mono_width = Console->CalcTextSizeA(Size, FLT_MAX, 0.0f, "A").x;

  ImFontConfig config;
  config.MergeMode = true;
  config.GlyphMinAdvanceX = mono_width;
  config.GlyphMaxAdvanceX = mono_width;

  const std::string noto_path = font_file_path(FONT_FILE::SYMBOLS);
  if (std::filesystem::exists(noto_path))
  {
    io.Fonts->AddFontFromFileTTF(noto_path.c_str(), Size, &config, glyph_ranges);
  }

  const std::vector<char> &cjk = cjk_font_data();
  if (cjk.empty() == false)
  {
    config.FontDataOwnedByAtlas = false;          // shared, not the atlas's to free
    config.FontNo = 0;                            // Noto Sans CJK JP
    io.Fonts->AddFontFromMemoryTTF((void*)cjk.data(), (int)cjk.size(), Size, &config, halfwidth_ranges);
  }
#if IMGUI_VERSION_NUM < 19200
  io.Fonts->Build();
#endif
}

// The same font in bold, italic and both, for cells that have those attributes (same width, so the grid holds).  Not found: nullptr, and
//  the plain font is used for them.
static ImFont* load_console_variant(ImGuiIO &io, const char *path, float size)
{
  if (!std::filesystem::exists(path))
  {
    return nullptr;
  }
  ImFontConfig config;
  config.MergeMode = false;
  ImFont *font = io.Fonts->AddFontFromFileTTF(path, size, &config, glyph_ranges);
  if (font != nullptr)
  {
    merge_console_fallbacks(io, font, size);
  }
  return font;
}

// The console font, loaded the way rasfled2's screen4.cpp loads it: DejaVu Sans Mono, the
//  symbol ranges a terminal needs, and NotoSansSymbols2 merged in with every symbol forced
//  to the width of one character.
static ImFont* load_console_font(ImGuiIO &io, float size)
{
  ImFontConfig config;
  config.MergeMode = false;

  ImFont *console = io.Fonts->AddFontFromFileTTF(font_file_path(FONT_FILE::MONO).c_str(),
                                                  size, &config, glyph_ranges);
  if (console == nullptr)
  {
    fprintf(stderr, "[Warning] %s not found.  Using the ImGui default font.\n", font_file_path(FONT_FILE::MONO).c_str());
    return io.Fonts->AddFontDefault();
  }

  merge_console_fallbacks(io, console, size);

  return console;
}

// The arguments, as UTF-8 text (on Windows the command line is read as wide characters, so that any name arrives whole).
static std::vector<std::string> program_arguments(int Argc, char **Argv)
{
  std::vector<std::string> args;
#ifdef _WIN32
  (void)Argc;
  (void)Argv;
  int count = 0;
  wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &count);
  if (wide != nullptr)
  {
    for (int i = 1; i < count; i++)
    {
      const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
      std::string text(size > 0 ? (size_t)size - 1 : 0, '\0');
      if (size > 1)
      {
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, text.data(), size, nullptr, nullptr);
      }
      args.push_back(text);
    }
    LocalFree(wide);
  }
#else
  for (int i = 1; i < Argc; i++)
  {
    args.push_back(Argv[i]);
  }
#endif
  return args;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
  // imterm is a window program on Windows (no console box behind it), so what it prints to stderr would go nowhere: it goes to a file.
  {
    const char *local = getenv("LOCALAPPDATA");
    if (local != nullptr && *local != '\0')
    {
      std::error_code ignored;
      const std::filesystem::path folder = std::filesystem::path(local) / "imterm";
      std::filesystem::create_directories(folder, ignored);
      const std::string log = (folder / "imterm.log").string();
      if (freopen(log.c_str(), "w", stderr) == nullptr)
      {
        // (no log: nothing to do about it)
      }
    }
  }
#endif

  const COMMAND_LINE command_line = COMMAND_LINE::parse(program_arguments(argc, argv));
  if (command_line.HELP || command_line.PROBLEM.empty() == false)
  {
    if (command_line.PROBLEM.empty() == false)
    {
      fprintf(stderr, "imterm: %s\n", command_line.PROBLEM.c_str());
    }
#ifdef _WIN32
    // (A window program has no console to print to: it is said in a box.)
    const std::string said = (command_line.PROBLEM.empty() ? std::string() : "imterm: " + command_line.PROBLEM + "\n\n") + COMMAND_LINE::usage();
    MessageBoxA(nullptr, said.c_str(), "imterm", MB_OK | (command_line.PROBLEM.empty() ? MB_ICONINFORMATION : MB_ICONERROR));
#else
    fputs(COMMAND_LINE::usage(), command_line.PROBLEM.empty() ? stdout : stderr);
#endif
    return command_line.PROBLEM.empty() ? 0 : 2;
  }

  system_data sdSysData;

  glfwSetErrorCallback(glfw_error_callback);

#if defined(GLFW_PLATFORM_X11) && !defined(_WIN32)
  // GLFW 3.4 on Wayland crashes in glfwTerminate (wl_display_disconnect) on this desktop,
  //  so use X11 (XWayland).  IMTERM_PLATFORM=wayland (or auto) picks GLFW's own choice.
  {
    const char *platform = getenv("IMTERM_PLATFORM");
    if (platform == nullptr || std::string(platform) == "x11")
    {
      glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
    }
    else if (std::string(platform) == "wayland")
    {
      glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
    }
  }
#endif

  if (!glfwInit())
  {
    fprintf(stderr, "Graphics Set Error\n");
    return 2;
  }

  // OpenGL 3.0 + GLSL 130 on a desktop.  (rasfled uses ES 3.0 on the Pi.)
  const char *glsl_version = "#version 130";
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

  // The window starts at the size of the default grid (set after the first frame, when the font is known); after that the grid follows the window.
  GLFWwindow *window = glfwCreateWindow(900, 520, command_line.TITLE.c_str(), nullptr, nullptr);
  if (window == nullptr)
  {
    fprintf(stderr, "Window Error\n");
    glfwTerminate();
    return 2;
  }
#ifdef _WIN32
  match_title_bar_to_windows_theme(window);
#endif
  glfwSetWindowSizeLimits(window, 300, 150, GLFW_DONT_CARE, GLFW_DONT_CARE);
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  io.WantCaptureKeyboard = true;

  ImGui::StyleColorsDark();
  // StyleColorsDark's window background is (0.06, 0.06, 0.06, 0.94): a very dark grey, and see-through.  A terminal's is black.
  ImGui::GetStyle().Colors[ImGuiCol_WindowBg] = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
  ImGui::GetStyle().Colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init(glsl_version);

  // The default font is the first added (used by the buttons), then the console font.
  ImFont *ui_font = io.Fonts->AddFontFromFileTTF(font_file_path(FONT_FILE::MONO_BOLD).c_str(), CONSOLE_FONT_SIZE);
  sdSysData.PANEL_CONTROL.FONT_CONSOLE = load_console_font(io, CONSOLE_FONT_SIZE);
  sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD = load_console_variant(io, font_file_path(FONT_FILE::MONO_BOLD).c_str(), CONSOLE_FONT_SIZE);
  sdSysData.PANEL_CONTROL.FONT_CONSOLE_ITALIC = load_console_variant(io, font_file_path(FONT_FILE::MONO_ITALIC).c_str(), CONSOLE_FONT_SIZE);
  sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD_ITALIC = load_console_variant(io, font_file_path(FONT_FILE::MONO_BOLD_ITALIC).c_str(), CONSOLE_FONT_SIZE);

  // Start the first shell.  New output, from any console, wakes the loop below.
  std::atomic<bool> new_output{false};
  const auto wake = [&new_output]() { new_output = true; glfwPostEmptyEvent(); };
  TERMINAL::set_sixel_default(command_line.NO_SIXEL == false);        // (for this console and the ones made later)
  sdSysData.add_terminal(command_line.COMMAND, command_line.HOLD).set_on_output(wake);

  // Colors, as rasfled starts them.  The corpo theme color: IMTERM_CORPO=red (or orange, yellow, green, cyan, blue, purple, pink, white,
  //  grey, or RRGGBB) starts in corpo mode with it; otherwise it is red, and the Corpo button switches the mode on.
  {
    COLOR_COMBOS &colors = sdSysData.PANEL_CONTROL.COLOR_SELECT;
    sdSysData.PROGRAM_TIME.update_frame_time();
    colors.init_and_set_intensity(sdSysData.PROGRAM_TIME.current_frame_time(), 1.0f);
    colors.void_color_set(sdSysData.PROGRAM_TIME.current_frame_time(), RAS_RED);

    const char *corpo = getenv("IMTERM_CORPO");
    if (corpo != nullptr && *corpo != '\0')
    {
      corpo_theme_from_name(sdSysData, corpo);
      colors.void_color_v_set(sdSysData.PROGRAM_TIME.current_frame_time(), true);
    }
  }

  // The look of rasfled's windows and panels: its colors, and the shapes SCREEN4::create sets with them.
  SCREEN4 screen4;
  screen4.set_screen_default_colors(sdSysData);
  {
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.FrameRounding = 8.0f;
    style.ChildRounding = 8.0f;
    style.ScrollbarSize = 20.0f;
  }

  TERMINAL_SCREEN terminal_screen;
  terminal_screen.set_menu_hand(command_line.HANDED == COMMAND_LINE::HAND::LEFT ? RADIAL_MENU::HAND::LEFT
                                : command_line.HANDED == COMMAND_LINE::HAND::BOTH ? RADIAL_MENU::HAND::BOTH : RADIAL_MENU::HAND::RIGHT);
  terminal_screen.set_long_press(command_line.NO_TOUCH == false);
  terminal_screen.set_panel_border(false);       // (the console is the whole window: a border would only repeat its edge)

  // The user's settings (settings.h): the sizes of the text, the scrollbars and the buttons, and the room between things.  What is on the screen
  //  (applied) is what is handed down to the apps, with the style and colours just set, again whenever any of them changes.
  SETTINGS_WINDOW settings_window;
  settings_window.PATH = imterm_settings::settings_path();
  imterm_settings::load(settings_window.PATH, settings_window.SAVED);
  settings_window.LIVE = settings_window.SAVED;
  imterm_settings::SETTINGS applied = settings_window.LIVE;
  const ImGuiStyle base_style = ImGui::GetStyle();         // (the look rasfled has: the spacings are scaled from it)

  const auto share_theme = [&]()
  {
    terminal_screen.set_theme(make_theme(sdSysData.PANEL_CONTROL.COLOR_SELECT, ImGui::GetStyle(), applied.TEXT, applied.button_height()));
  };

  const auto apply_settings = [&](const imterm_settings::SETTINGS &Settings)
  {
    applied = imterm_settings::clamped(Settings);
    ImGuiStyle &style = ImGui::GetStyle();
    style.ScrollbarSize = applied.SCROLLBAR;
    style.ItemSpacing = ImVec2(base_style.ItemSpacing.x * applied.SPACING, base_style.ItemSpacing.y * applied.SPACING);
    style.ItemInnerSpacing = ImVec2(base_style.ItemInnerSpacing.x * applied.SPACING, base_style.ItemInnerSpacing.y * applied.SPACING);
    style.FramePadding = ImVec2(base_style.FramePadding.x * applied.SPACING, base_style.FramePadding.y * applied.SPACING);
#if IMGUI_VERSION_NUM >= 19200
    // (From ImGui 1.92 a font is drawn at the size given when it is bound: PushFont(font) means PushFont(font, font->LegacySize).  So the
    //  size of the text is the fonts' LegacySize, and the base size for what has no font of its own pushed.)
    for (ImFont *font : {ui_font, sdSysData.PANEL_CONTROL.FONT_CONSOLE, sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD,
                         sdSysData.PANEL_CONTROL.FONT_CONSOLE_ITALIC, sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD_ITALIC})
    {
      if (font != nullptr)
      {
        font->LegacySize = applied.TEXT;
      }
    }
    style.FontSizeBase = applied.TEXT;
#else
    applied.TEXT = CONSOLE_FONT_SIZE;        // (before ImGui 1.92 the size is fixed when the font is made)
#endif
    share_theme();
  };
  apply_settings(settings_window.LIVE);

  // The menu's "internal" items rasfled has: Corpo switches corpo mode (with its fade), Theme opens a small window to choose the color corpo mode
  //  uses; and one it has not, Settings (imterm's own look: see settings.h).  (The names are the ones the menu file keeps, so a menu made in rasfled works here.)
  bool theme_window_open = false;
  terminal_screen.add_action("corpo", "Corpo", [&sdSysData]()
  {
    sdSysData.PANEL_CONTROL.COLOR_SELECT.toggle_void_color(sdSysData.PROGRAM_TIME.current_frame_time());
  });
  terminal_screen.add_action("theme", "Theme", [&theme_window_open]() { theme_window_open = true; });
  terminal_screen.add_action("settings", "Settings", [&settings_window]() { settings_window.OPEN = true; });

  // The radial menu's items are kept in $XDG_CONFIG_HOME/imterm/radial_menu.json (or ~/.config/imterm/radial_menu.json); on Windows,
  //  in %APPDATA%\imterm\radial_menu.json.
  {
#ifdef _WIN32
    const char *app_data = getenv("APPDATA");
    if (app_data != nullptr && *app_data != '\0')
    {
      terminal_screen.set_menu_file(std::string(app_data) + "\\imterm\\radial_menu.json");
    }
#else
    const char *config = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if (config != nullptr && *config != '\0')
    {
      terminal_screen.set_menu_file(std::string(config) + "/imterm/radial_menu.json");
    }
    else if (home != nullptr && *home != '\0')
    {
      terminal_screen.set_menu_file(std::string(home) + "/.config/imterm/radial_menu.json");
    }
#endif
  }

  // A menu that imterm makes itself (there is no file yet) has Settings in it, so that the way to them can be found.  A menu the user has
  //  already made is left as it is: Settings is an item they can add (Menu editor, "Settings").
  {
    const std::string &menu_file = terminal_screen.menu_config().file();
    std::error_code not_found;
    if (menu_file.empty() == false && std::filesystem::exists(menu_file, not_found) == false)
    {
      MENU_ENTRY settings_item;
      settings_item.TYPE = MENU_ENTRY::TYPE_OF::INTERNAL;
      settings_item.ACTION = "settings";
      terminal_screen.menu_config().ITEMS.push_back(settings_item);
    }
  }

  // The textures of an ImGui app running in a console (imgui_layer.h): plain OpenGL, made and changed between frames, the old binding put back.
  {
    LAYER_TEXTURES textures;
    textures.CREATE = [](int Width, int Height) -> uint64_t
    {
      GLint last = 0;
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &last);
      GLuint name = 0;
      glGenTextures(1, &name);
      if (name == 0)
      {
        return 0;
      }
      glBindTexture(GL_TEXTURE_2D, name);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      const std::vector<unsigned char> empty((size_t)Width * (size_t)Height * 4, 0);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, Width, Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, empty.data());
      glBindTexture(GL_TEXTURE_2D, (GLuint)last);
      return (uint64_t)name;
    };
    textures.UPDATE = [](uint64_t Handle, int X, int Y, int Width, int Height, const uint8_t *Pixels)
    {
      GLint last = 0;
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &last);
      glBindTexture(GL_TEXTURE_2D, (GLuint)Handle);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexSubImage2D(GL_TEXTURE_2D, 0, X, Y, Width, Height, GL_RGBA, GL_UNSIGNED_BYTE, Pixels);
      glBindTexture(GL_TEXTURE_2D, (GLuint)last);
    };
    textures.DESTROY = [](uint64_t Handle)
    {
      const GLuint name = (GLuint)Handle;
      glDeleteTextures(1, &name);
    };
    terminal_screen.set_layer_textures(std::move(textures));
  }

  bool window_fitted = false;
  const ImVec4 clear_color = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);

  // For tests: IMTERM_EXIT_AFTER_FRAMES=N closes the window as if the user had, after N frames.
  const char *exit_after = getenv("IMTERM_EXIT_AFTER_FRAMES");
  long frames_left = exit_after ? atol(exit_after) : -1;

  // Frame pacing.  A terminal mostly sits still, so frames are not drawn at the screen's rate all the time:
  //   something happening (input, output, a new window size):  up to FRAMES_PER_SECOND, and on for STAY_AWAKE after the last of it
  //                                                            (the color fades take 2 seconds);
  //   nothing happening:                                       the loop sleeps, waking every IDLE_WAIT for the blinking cursor,
  //                                                            and at once for input or output.
  //  While consoles slide, every frame of the screen is drawn (the screen's own rate paces it: SwapInterval above); the
  //  SLIDE_LIMIT is only for where there is no screen to wait for.
  const double FRAMES_PER_SECOND = 30.0;
  const double SLIDE_LIMIT = 250.0;
  const double STAY_AWAKE = 2.5;
  const double IDLE_WAIT = 0.125;
  double awake_until = glfwGetTime() + STAY_AWAKE;
  double last_frame = 0.0;
  int last_width = 0;
  int last_height = 0;

  while (!glfwWindowShouldClose(window))
  {
    // A console whose shell ended loses its tab.  The last one closes the window.
    terminal_screen.close_exited(sdSysData);
    if (sdSysData.TERMINAL_THREADS.empty())
    {
      break;
    }

    if (frames_left >= 0 && frames_left-- == 0)
    {
      glfwSetWindowShouldClose(window, GLFW_TRUE);
      continue;
    }

    if (glfwGetTime() < awake_until || frames_left >= 0)
    {
      // An ImGui app that is sending frames is drawn at the screen's own rate (as a slide is), not at the idle rate.
      bool app_streaming = false;
      const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
      for (auto &terminal : sdSysData.TERMINAL_THREADS)
      {
        app_streaming = app_streaming || terminal->imgui_layer().streaming(now);
      }
      const double wait = last_frame + 1.0 / (terminal_screen.is_sliding() || app_streaming ? SLIDE_LIMIT : FRAMES_PER_SECOND) - glfwGetTime();
      if (wait > 0.0)
      {
        std::this_thread::sleep_for(std::chrono::duration<double>(wait));
      }
      glfwPollEvents();
    }
    else
    {
      glfwWaitEventsTimeout(IDLE_WAIT);
    }
    last_frame = glfwGetTime();

    // Anything new?  (Input waits in ImGui's queue until NewFrame takes it.)
    {
      int width = 0;
      int height = 0;
      glfwGetFramebufferSize(window, &width, &height);
      if (new_output.exchange(false) || ImGui::GetCurrentContext()->InputEventsQueue.Size > 0 ||
          width != last_width || height != last_height)
      {
        awake_until = last_frame + STAY_AWAKE;
      }
      last_width = width;
      last_height = height;
    }

    sdSysData.PROGRAM_TIME.update_frame_time();
    sdSysData.PANEL_CONTROL.COLOR_SELECT.set_frame_time(sdSysData.PROGRAM_TIME.current_frame_time());   // (as SCREEN4::draw does)
    if (sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_is_changing())      // (as SCREEN4::draw does)
    {
      screen4.set_screen_default_colors(sdSysData);
      share_theme();
    }

    if (settings_window.APPLY)           // (between frames: a font size changed in the middle of one would be half in it)
    {
      settings_window.APPLY = false;
      apply_settings(settings_window.LIVE);
      awake_until = glfwGetTime() + STAY_AWAKE;
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    // Fit the window to the default grid, once: DEFAULT_COLS x DEFAULT_ROWS cells of the console font.
    if (!window_fitted)
    {
      ImGui::PushFont(sdSysData.PANEL_CONTROL.FONT_CONSOLE);
      const float cell_w = ImGui::CalcTextSize(std::string(100, 'M').c_str()).x / 100.0f;
      const float cell_h = ImGui::GetFontSize();
      ImGui::PopFont();

      const ImGuiStyle &style = ImGui::GetStyle();
      glfwSetWindowSize(window,       // (the window's padding twice: left and right, top and bottom; the panel has no border or padding of its own)
                        (int)(cell_w * TERMINAL::DEFAULT_COLS + style.WindowPadding.x * 2.0f + 1.0f),
                        (int)(cell_h * TERMINAL::DEFAULT_ROWS + style.WindowPadding.y * 2.0f + 1.0f));
      window_fitted = true;
    }

    // One window filling the program window, holding the terminal.
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("imterm", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus);
    const size_t consoles_before = sdSysData.TERMINAL_THREADS.size();
    terminal_screen.display(sdSysData);
    if (sdSysData.TERMINAL_THREADS.size() > consoles_before)     // a new one ("+", or a swipe down)
    {
      for (auto &terminal : sdSysData.TERMINAL_THREADS)
      {
        terminal->set_on_output(wake);
      }
    }
    ImGui::End();

    if (settings_window.OPEN)
    {
      draw_settings_window(settings_window, theme_window_open);
    }
    if (theme_window_open)
    {
      draw_theme_window(sdSysData, theme_window_open);
    }

    ImGui::Render();
    int display_w, display_h;
    glfwGetFramebufferSize(window, &display_w, &display_h);
    glViewport(0, 0, display_w, display_h);
    glClearColor(clear_color.x, clear_color.y, clear_color.z, clear_color.w);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);
  }

  for (auto &terminal : sdSysData.TERMINAL_THREADS)
  {
    terminal->set_on_output(nullptr);                   // The reader must not call GLFW once it is closing.
  }

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();

  glfwDestroyWindow(window);
  glfwTerminate();

  return 0;
}
