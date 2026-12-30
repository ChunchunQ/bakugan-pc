// Bakugan Battle Brawlers PC port, public (offline) build: see offline_setup.h.
#include "offline_setup.h"

#include <cstdlib>
#include <string>
#include <system_error>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// The settings the ReGPU glue (regpu/src/regpu_graphics_system.cpp) reads by name. Change them in bakugan.toml.
REXCVAR_DEFINE_STRING(bakugan_render, "auto", "BAKUGAN", "Render resolution: auto, 720p, 1080p, 1440p or 4k");
REXCVAR_DEFINE_INT32(bakugan_fps, 60, "BAKUGAN", "Pictures a second: 30 (the game's own), 60, 120, 144, 165, 180 or 240 (drawn between the game's own)");
REXCVAR_DEFINE_STRING(bakugan_wide, "full", "BAKUGAN", "Screens wider than 16:9: full (the whole screen, a wider view) or 16:9 (between black bars)");
REXCVAR_DEFINE_INT32(bakugan_msaa, 1, "BAKUGAN", "Anti-aliasing (MSAA) samples per pixel: 1 (off), 2, 4 or 8");
REXCVAR_DEFINE_STRING(bakugan_upscaler, "off", "BAKUGAN",
                      "Upscaling: off, dlaa, dlss_quality, dlss_balanced, dlss_performance (NVIDIA), fsr_native, fsr_quality, fsr_balanced, fsr_performance (AMD)");
REXCVAR_DEFINE_STRING(bakugan_neural, "off", "BAKUGAN", "DLSS 5 neural rendering: off, on (fast model) or full (nvngx_dlssnr.dll beside the exe, NVIDIA RTX)");
REXCVAR_DEFINE_STRING(bakugan_framegen, "off", "BAKUGAN", "Frame generation: off, fsr or dlss (their runtimes beside the exe)");
REXCVAR_DEFINE_STRING(bakugan_button_icons, "auto", "BAKUGAN", "Buttons in the game's menus: auto (keys when the keyboard plays), xbox, ps or kb");
REXCVAR_DEFINE_STRING(bakugan_language, "en", "BAKUGAN", "Game language: en, de, fr, es, it, nl or sv (at the next start)");
REXCVAR_DEFINE_STRING(bakugan_game_path, "", "BAKUGAN", "The game files: a folder with default.xex (empty: <exe folder>\\Game)");

namespace bakugan {
namespace {
std::filesystem::path g_root;

std::string Utf8(const std::filesystem::path& p) {
  const auto u8 = p.u8string();
  return std::string(u8.begin(), u8.end());
}

bool HasGame(const std::filesystem::path& p) {
  std::error_code ec;
  return !p.empty() && std::filesystem::is_regular_file(p / "default.xex", ec);
}

// What the ReGPU glue (regpu/src/bakugan_button_icons.cpp) paints on the game's buttons: "xbox", "ps" or "kb:<button>=<key>;..."
void SetButtonIcons() {
#if defined(_WIN32)
  const std::string mode = REXCVAR_GET(bakugan_button_icons);
  std::string env = mode == "ps" ? "ps" : "xbox";
  if (mode == "kb" || (mode == "auto" && rex::cvar::Query<bool>("mnk_mode"))) {
    env = "kb:";
    for (const char* id : {"lstick_up", "lstick_down", "lstick_left", "lstick_right", "a", "b", "x", "y", "left_trigger", "right_trigger",
                           "left_shoulder", "right_shoulder", "lstick_press", "rstick_press", "start", "back"})
      env += std::string(id) + "=" + rex::cvar::Query<std::string>(std::string("keybind_") + id) + ";";
  }
  SetEnvironmentVariableA("MK9_BUTTON_ICONS", env.c_str());
#endif
}
}  // namespace

void SetSetupFonts(ImFont*, ImFont*) {}
void LoadUiFonts(ImFontAtlas*, ImFont** body, ImFont** title) {
  if (body) *body = nullptr;   // ImGui's own font
  if (title) *title = nullptr;
}

void ConfigurePaths(rex::PathConfig& paths) {
  g_root = rex::filesystem::GetExecutableFolder();
  if (paths.game_data_root.empty()) {   // --game_data_root on the command line wins
    std::filesystem::path game = std::filesystem::u8path(std::string(REXCVAR_GET(bakugan_game_path)));
    if (!HasGame(game)) game = g_root / "Game";
    paths.game_data_root = game;
  }
  if (rex::cvar::Query<std::string>("user_data_root").empty()) paths.user_data_root = g_root / "userdata";
  if (rex::cvar::Query<std::string>("cache_root").empty()) paths.cache_root = paths.user_data_root / "cache";
  // ReGPU reads its cache folder from these cvars
  rex::cvar::SetFlagByName("user_data_root", Utf8(paths.user_data_root));
  rex::cvar::SetFlagByName("cache_root", Utf8(paths.cache_root));
}

void ApplyStartSettings(rex::RuntimeConfig& config) {
#if defined(_WIN32)
  _putenv_s("REGPU_NO_OVERLAY", "1");   // ReGPU's shader compiler panel stays off
  std::error_code ec;
  const bool regpu = std::filesystem::exists(rex::filesystem::GetExecutableFolder() / "rexgpu-regpu.dll", ec);
  if (regpu && (config.gpu_plugin.empty() || config.gpu_plugin == "regpu")) {
    config.gpu_plugin = "regpu";
    rex::cvar::SetFlagByName("gpu_plugin", "regpu");
    rex::cvar::SetFlagByName("gpu_backend", "d3d12");
  }
#endif
  SetButtonIcons();
  rex::cvar::SetFlagByName("vsync", "true");
  rex::cvar::SetFlagByName("video_mode_refresh_rate", "60");
  if (rex::cvar::Query<int32_t>("anisotropic_override") < 0) rex::cvar::SetFlagByName("anisotropic_override", "5");
  const std::string lang = REXCVAR_GET(bakugan_language);   // XGetLanguage answers the SDK's user_language
  rex::cvar::SetFlagByName("user_language", lang == "fr" ? "4" : lang == "de" ? "3" : lang == "it" ? "6" : lang == "es" ? "5" : lang == "nl" ? "16" : lang == "sv" ? "13" : "1");
  if (config.gpu_plugin.empty()) config.gpu_plugin = "xenos";
  REXLOG_INFO("[bakugan] offline build: renderer {}", config.gpu_plugin);
}

rex::PathConfig FinalizePaths(const rex::PathConfig& defaults) {
  rex::PathConfig paths = defaults;
  if (!HasGame(paths.game_data_root))
    REXLOG_ERROR("[bakugan] no default.xex in {}: put the game's files there (README.md)", Utf8(paths.game_data_root));
  else
    REXLOG_INFO("[bakugan] game files: {}", Utf8(paths.game_data_root));
  rex::cvar::SetFlagByName("bakugan_game_path", Utf8(paths.game_data_root));
#if defined(_WIN32)
  // the ReGPU glue's first-start shader search reads the game from here
  SetEnvironmentVariableW(L"BAKUGAN_GAME_DIR", paths.game_data_root.wstring().c_str());
#endif
  return paths;
}

void CreateSetupUi(rex::ui::ImGuiDrawer*, std::function<rex::input::InputSystem*()>, std::function<void()>) {}
bool SetupUiBlocksInput() { return false; }
void NotePresent() {}

}  // namespace bakugan
