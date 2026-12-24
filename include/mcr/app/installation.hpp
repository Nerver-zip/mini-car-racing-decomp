#pragma once

// Where a managed installation keeps its parts. The game and the launcher
// share this file so that both resolve the same base data.
//
//   <root>/MiniCarRacing[.exe]         stable entry point
//   <root>/installation.json           installation record, written last
//   <root>/launcher/<version>/         launcher program files
//   <root>/game/<version>/             game program files
//   <root>/assets/<name>/<version>/    asset packages (asset_package.hpp)
//   <root>/data/original/              the player's two verified files
//   <root>/packages/                   retained packages for offline repair
//   <root>/staging/, <root>/downloads/ disposable work
//   <root>/locks/                      locks between processes

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

namespace mcr::app {

struct OriginalFile {
    std::string_view name;
    std::uint64_t size;
    std::string_view sha256;
};

// docs/decisions/0001-ASPHALT-DUELL-REFERENCE.md
inline constexpr OriginalFile original_dat{
    "datfile.dat", 475009693U, "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"};
inline constexpr OriginalFile original_executable{
    "AsphaltDuell.exe", 512000U,
    "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"};

struct InstallationPaths {
    std::filesystem::path root;

    [[nodiscard]] std::filesystem::path record() const { return root / "installation.json"; }
    [[nodiscard]] std::filesystem::path original() const { return root / "data" / "original"; }
    [[nodiscard]] std::filesystem::path games() const { return root / "game"; }
    [[nodiscard]] std::filesystem::path launchers() const { return root / "launcher"; }
    [[nodiscard]] std::filesystem::path assets() const { return root / "assets"; }
    [[nodiscard]] std::filesystem::path packages() const { return root / "packages"; }
    [[nodiscard]] std::filesystem::path staging() const { return root / "staging"; }
    [[nodiscard]] std::filesystem::path downloads() const { return root / "downloads"; }
    [[nodiscard]] std::filesystem::path locks() const { return root / "locks"; }
    // Held shared by every running game, exclusively while files change.
    [[nodiscard]] std::filesystem::path game_lock() const { return locks() / "game.lock"; }
    // Held exclusively by the one launcher that modifies the installation.
    [[nodiscard]] std::filesystem::path install_lock() const { return locks() / "install.lock"; }
};

// The installation that owns a program in <root>/game/<version>/ or
// <root>/launcher/<version>/, or nullopt for a portable copy or a checkout.
[[nodiscard]] std::optional<InstallationPaths>
managed_installation(const std::filesystem::path &executable_dir);

} // namespace mcr::app
