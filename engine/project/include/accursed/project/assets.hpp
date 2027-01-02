// Made by AI
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "accursed/audio/sound_clip.hpp"
#include "accursed/kernel/module.hpp"
#include "accursed/project/model.hpp"

namespace accursed {

// When a file was last written, and what is in it. The time alone can stay the same
// when a file is written twice quickly, so the size and a hash of the contents are kept too.
struct FileStamp {
    std::filesystem::file_time_type time{};
    std::uintmax_t size = 0;
    std::uint64_t hash = 0;
    bool operator==(const FileStamp&) const = default;
};
// When each of the game's files was last saved, to notice changes.
using SaveTimes = std::map<std::filesystem::path, FileStamp>;

// The "assets" contract: finds and reads the models, pictures and sounds of a game.
// A game can have more than one folder: its own, and then one for each content pack or mod. When
// the same file is in more than one, the last folder wins.
class Assets {
public:
    virtual ~Assets() = default;

    virtual void setFolders(std::vector<std::filesystem::path> folders) = 0;
    [[nodiscard]] virtual const std::vector<std::filesystem::path>& folders() const = 0;

    // Asked for more folders each time that a game loads, such as those of its mods.
    using MoreFolders = std::function<std::vector<std::filesystem::path>(const std::filesystem::path& game)>;
    virtual void addFolders(MoreFolders more) = 0;
    // Uses a game's folder, and those that belong to it.
    virtual void openGame(const std::filesystem::path& game) = 0;

    // Names are compared with a game's folder, such as "sounds/step.wav". One that tries to leave
    // that folder is never found.
    [[nodiscard]] virtual std::optional<std::filesystem::path> find(const std::string& name) const = 0;
    // Every file right inside of a folder with one of these endings, in alphabetical order.
    [[nodiscard]] virtual std::vector<std::string> list(const std::string& folder, const std::vector<std::string>& endings) const = 0;
    // before is the last look, so a file that has not changed lately can keep its old hash.
    // A first look hashes only a file written lately. An older file keeps hash 0 until it changes.
    [[nodiscard]] virtual SaveTimes times(const SaveTimes& before = {}) const = 0;

    // Each is read once, and again after its file was saved. They throw a ProjectError.
    [[nodiscard]] virtual std::shared_ptr<const Model> model(const std::string& name) = 0;     // such as "player/hero", from the folder models
    [[nodiscard]] virtual std::shared_ptr<const Image> picture(const std::string& name) = 0;   // such as "coin.png", from pictures
    [[nodiscard]] virtual std::shared_ptr<const SoundClip> sound(const std::string& name) = 0; // such as "step.wav", from sounds

    // Importers: how to read files with another ending, such as ".obj". A second one for the same
    // ending takes the place of the first.
    template <typename Asset>
    using Importer = std::function<Asset(const std::filesystem::path& file, const std::string& name)>;
    virtual void addModelImporter(const std::string& ending, Importer<Model> importer) = 0;
    virtual void addPictureImporter(const std::string& ending, Importer<Image> importer) = 0;
    virtual void addSoundImporter(const std::string& ending, Importer<SoundClip> importer) = 0;
    // The endings that can be read, for messages and file windows.
    [[nodiscard]] virtual std::vector<std::string> modelEndings() const = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeAssets();
// The same without a kernel, for tools.
[[nodiscard]] std::shared_ptr<Assets> openAssets(std::vector<std::filesystem::path> folders);

} // namespace accursed
