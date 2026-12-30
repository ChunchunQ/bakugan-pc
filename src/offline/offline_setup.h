// Bakugan Battle Brawlers PC port, public (offline) build: paths and settings without the NOBK.Online part.
// The NOBK.Online build has a pre-game window, the account sign-in, in-game updates and the F1 SETTINGS tab here
// (not in this repository). This build:
//  - finds the game in <folder of bakugan.exe>\Game (a folder with default.xex) or where --game_data_root points,
//  - keeps saves and the shader cache in <folder of bakugan.exe>\userdata,
//  - reads the settings from bakugan.toml beside the exe (the cvars below; see README.md "Settings"),
//  - uses the ReGPU renderer (rexgpu-regpu.dll beside the exe) when it is there, else the SDK's Xenos renderer.
#pragma once

#include <filesystem>
#include <functional>

struct ImFont;
struct ImFontAtlas;

namespace rex {
struct PathConfig;
struct RuntimeConfig;
namespace ui { class ImGuiDrawer; }
namespace input { class InputSystem; }
}  // namespace rex

namespace bakugan {

void SetSetupFonts(ImFont* body, ImFont* title);
void ConfigurePaths(rex::PathConfig& paths);
void LoadUiFonts(ImFontAtlas* atlas, ImFont** body, ImFont** title);
void ApplyStartSettings(rex::RuntimeConfig& config);
rex::PathConfig FinalizePaths(const rex::PathConfig& defaults);
void CreateSetupUi(rex::ui::ImGuiDrawer* drawer, std::function<rex::input::InputSystem*()> input,
                   std::function<void()> quit);
bool SetupUiBlocksInput();
void NotePresent();

}  // namespace bakugan
