#pragma once
#include <filesystem>
#include <memory>

namespace presentation {
class GamePresenter;
bool launch_power_host();
bool confirm_game_quit(bool clear_pending);
std::filesystem::path game_resources(const std::filesystem::path& local);
// Owns the native application-menu action and its reusable Settings window.
// Destroy before the presenter and SDL's application menu.
class SettingsWindow {
  public:
    virtual ~SettingsWindow() = default;
};
std::unique_ptr<SettingsWindow> make_settings_window(GamePresenter& presenter);
} // namespace presentation
