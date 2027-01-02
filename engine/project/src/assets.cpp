// Made by AI
#include "accursed/project/assets.hpp"
#include "accursed/project/importers.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <fstream>
#include <set>
#include <utility>

#include "accursed/kernel/kernel.hpp"
#include "accursed/project/game_files.hpp"
#include "accursed/rendering/image_file.hpp"

namespace accursed {

namespace {

namespace fs = std::filesystem;

// The folders of a game that are watched for changes. Saved games are not among them.
constexpr const char* watched[] = {"scenes", "models", "animations", "sounds", "pictures", "structures", "scripts", "languages", "add"};
// A file written this lately is hashed, because a coarse clock can hide a second write.
constexpr auto lately = std::chrono::seconds(3);

std::uint64_t hashOf(const fs::path& file) {
    std::uint64_t hash = 14695981039346656037ull;
    std::ifstream in(file, std::ios::binary);
    char buffer[4096];
    while (in.read(buffer, sizeof buffer) || in.gcount() > 0) {
        for (std::streamsize i = 0; i < in.gcount(); ++i) {
            hash ^= static_cast<unsigned char>(buffer[i]);
            hash *= 1099511628211ull;
        }
    }
    return hash;
}

// Files of one kind that were read, with when they were saved.
template <typename Asset>
class Kept {
public:
    std::map<std::string, Assets::Importer<Asset>> importers;

    std::shared_ptr<const Asset> get(const fs::path& file, const std::string& name) {
        const Stamp now = stampOf(file);
        const Stamp skin = stampOf(fs::path(file).replace_extension(".png")); // a model's skins are in a picture next to it
        auto& known = known_[file];
        if (known.asset && same(known.file, now) && same(known.skin, skin)) return known.asset;
        known.asset = std::make_shared<const Asset>(importers.at(lowercase(toText(file.extension())))(file, name));
        known.file = now;
        known.skin = skin;
        return known.asset;
    }

private:
    struct Stamp {
        fs::file_time_type time{};
        std::uintmax_t size = 0;
        std::uint64_t hash = 0;
    };
    static Stamp stampOf(const fs::path& file) {
        Stamp stamp;
        std::error_code none;
        stamp.time = fs::last_write_time(file, none);
        if (none) {
            stamp.time = fs::file_time_type::min();
            return stamp;
        }
        stamp.size = fs::file_size(file, none);
        if (none) stamp.size = 0;
        if (stamp.time + lately >= fs::file_time_type::clock::now()) stamp.hash = hashOf(file);
        return stamp;
    }
    static bool same(const Stamp& known, const Stamp& now) {
        if (known.time != now.time || known.size != now.size) return false;
        // A lately written file can keep the same time, so its hash decides.
        if (now.time + lately >= fs::file_time_type::clock::now()) return known.hash == now.hash;
        return true;
    }
    struct Known {
        std::shared_ptr<const Asset> asset;
        Stamp file;
        Stamp skin;
    };
    std::map<fs::path, Known> known_;
};

class AssetLibrary final : public Module, public Assets {
public:
    AssetLibrary() {
        for (const auto& [ending, importer] : modelImporters()) models_.importers[ending] = importer;
        models_.importers[".txt"] = loadModel;
        for (const char* ending : {".png", ".jpg", ".bmp"}) pictures_.importers[ending] = [](const fs::path& file, const std::string&) { return readImage(file); };
        sounds_.importers[".wav"] = [](const fs::path& file, const std::string& name) { return readWav(readTextFile(file, name)); };
    }

    ModuleInfo info() const override { return {"AI_accursed-assets", {0, 1}, {{"assets", {1, 1}}}, {}}; }
    void start(Kernel& kernel) override { kernel.provide<Assets>(*this); }
    void stop() noexcept override { more_.clear(); }

    void setFolders(std::vector<fs::path> folders) override { folders_ = std::move(folders); }
    const std::vector<fs::path>& folders() const override { return folders_; }
    void addFolders(MoreFolders more) override { more_.push_back(std::move(more)); }
    void openGame(const fs::path& game) override {
        std::vector<fs::path> all{game};
        for (const auto& more : more_) {
            for (auto& folder : more(game)) all.push_back(std::move(folder));
        }
        folders_ = std::move(all);
    }

    std::optional<fs::path> find(const std::string& name) const override {
        const fs::path inside = toPath(name);
        if (name.empty() || inside.is_absolute() || inside.has_root_name() || inside.has_root_directory()) return std::nullopt;
        for (const auto& step : inside) {
            if (step == "..") return std::nullopt;
        }
        for (auto folder = folders_.rbegin(); folder != folders_.rend(); ++folder) {
            std::error_code none;
            if (fs::is_regular_file(*folder / inside, none)) return *folder / inside;
        }
        return std::nullopt;
    }

    std::vector<std::string> list(const std::string& folder, const std::vector<std::string>& endings) const override {
        std::set<std::string> names;
        for (const auto& own : folders_) {
            std::error_code none;
            for (fs::directory_iterator entry(own / toPath(folder), none), end; !none && entry != end; entry.increment(none)) {
                const std::string ending = lowercase(toText(entry->path().extension()));
                if (std::find(endings.begin(), endings.end(), ending) != endings.end()) names.insert(folder + "/" + toText(entry->path().filename()));
            }
        }
        return {names.begin(), names.end()};
    }

    SaveTimes times(const SaveTimes& before) const override {
        SaveTimes times;
        const auto written = fs::file_time_type::clock::now();
        const auto note = [&](const fs::path& file) {
            std::error_code gone;
            const auto time = fs::last_write_time(file, gone);
            if (gone) return;
            FileStamp stamp;
            stamp.time = time;
            stamp.size = fs::file_size(file, gone);
            if (gone) stamp.size = 0;
            const auto earlier = before.find(file);
            // Hash only a file written in the last few seconds. An older file keeps the hash from
            // the last look, or 0 if this is the first look. A change then shows up as a new time.
            if (time + lately >= written) {
                stamp.hash = hashOf(file);
            } else if (earlier != before.end() && earlier->second.time == time && earlier->second.size == stamp.size) {
                stamp.hash = earlier->second.hash;
            }
            times[file] = stamp;
        };
        for (const auto& folder : folders_) {
            note(folder / "game.txt");
            note(folder / "mod.txt");
            note(folder / "mods" / "mods.txt");
            for (const char* within : watched) {
                std::error_code none;
                for (fs::recursive_directory_iterator entry(folder / within, none), end; !none && entry != end; entry.increment(none)) {
                    // Files that are only half written have this ending.
                    std::error_code gone;
                    if (entry->is_regular_file(gone) && entry->path().extension() != ".saving") note(entry->path());
                }
            }
        }
        return times;
    }

    std::shared_ptr<const Model> model(const std::string& name) override {
        // The engine's own file first, because that is the one the editor changes.
        if (const auto file = find("models/" + name + ".txt")) return read(models_, *file, "models/" + name + ".txt");
        for (const auto& [ending, importer] : models_.importers) {
            if (const auto file = find("models/" + name + ending)) return read(models_, *file, "models/" + name + ending);
        }
        throw ProjectError("There is no model named '" + name + "'. Expected models/" + name + ".txt");
    }
    std::shared_ptr<const Image> picture(const std::string& name) override { return named(pictures_, "pictures/", name); }
    std::shared_ptr<const SoundClip> sound(const std::string& name) override { return named(sounds_, "sounds/", name); }

    void addModelImporter(const std::string& ending, Importer<Model> importer) override { models_.importers[lowercase(ending)] = std::move(importer); }
    void addPictureImporter(const std::string& ending, Importer<Image> importer) override { pictures_.importers[lowercase(ending)] = std::move(importer); }
    void addSoundImporter(const std::string& ending, Importer<SoundClip> importer) override { sounds_.importers[lowercase(ending)] = std::move(importer); }
    std::vector<std::string> modelEndings() const override {
        std::vector<std::string> all;
        for (const auto& [ending, importer] : models_.importers) all.push_back(ending);
        return all;
    }

private:
    template <typename Asset>
    static std::shared_ptr<const Asset> read(Kept<Asset>& kept, const fs::path& file, const std::string& name) {
        try {
            return kept.get(file, name);
        } catch (const ProjectError&) {
            throw;
        } catch (const std::exception& error) {
            throw ProjectError(name + ": " + error.what());
        }
    }

    template <typename Asset>
    std::shared_ptr<const Asset> named(Kept<Asset>& kept, const std::string& folder, const std::string& name) {
        const auto file = find(folder + name);
        if (!file) throw ProjectError("There is no file named " + folder + name);
        if (!kept.importers.contains(lowercase(toText(file->extension())))) {
            std::string known;
            for (const auto& [ending, importer] : kept.importers) known += (known.empty() ? "" : ", ") + ending;
            throw ProjectError(folder + name + " cannot be read. The endings that can are: " + known);
        }
        return read(kept, *file, folder + name);
    }

    std::vector<fs::path> folders_;
    std::vector<MoreFolders> more_;
    Kept<Model> models_;
    Kept<Image> pictures_;
    Kept<SoundClip> sounds_;
};

} // namespace

std::unique_ptr<Module> makeAssets() { return std::make_unique<AssetLibrary>(); }

std::shared_ptr<Assets> openAssets(std::vector<fs::path> folders) {
    auto assets = std::make_shared<AssetLibrary>();
    assets->setFolders(std::move(folders));
    return assets;
}

SaveTimes saveTimes(const fs::path& folder) { return openAssets({folder})->times(); }

} // namespace accursed
