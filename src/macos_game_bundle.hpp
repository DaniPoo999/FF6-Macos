#pragma once

// Both launch identities live in one signed game bundle. Only the outer
// app has game content. The Builder creates the helper after extraction.
namespace macos_game {
inline constexpr char low_power_app[] = "Contents/Helpers/Final Fantasy VI.app";
inline constexpr char low_power_id[] = "org.ff6native.game.lowpower";
} // namespace macos_game
