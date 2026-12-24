#include "mcr/launcher/package.hpp"

#include "json.hpp"

#include "mcr/core/semver.hpp"
#include "mcr/platform/files.hpp"

#include "miniz.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <map>
#include <memory>
#include <set>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {

constexpr std::string_view manifest_name = "manifest.json";
constexpr std::size_t max_manifest_size = 1U << 20U;

[[noreturn]] void malformed(const std::string &detail) {
    throw LauncherError(LauncherError::Kind::untrusted, "The package is damaged and was not used.",
                        detail);
}

std::string folded(std::string_view text) {
    std::string result(text);
    for (char &c : result)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

bool is_sha256(std::string_view text) {
    return text.size() == 64 && std::ranges::all_of(text, [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

class Archive {
  public:
    explicit Archive(const PackageSource &source)
        : file_(source.path, std::ios::binary), offset_(source.offset) {
        std::error_code error;
        const auto size = fs::file_size(source.path, error);
        if (!file_ || error || offset_ > size || source.size > size - offset_)
            malformed("cannot open " + platform::utf8(source.path));
        size_ = source.size ? source.size : size - offset_;
        if (size_ > max_package_size)
            malformed("the archive is too large");
        zip_.m_pRead = [](void *self, mz_uint64 at, void *into, size_t count) -> size_t {
            auto &archive = *static_cast<Archive *>(self);
            if (at > archive.size_ || count > archive.size_ - at)
                return 0;
            archive.file_.clear();
            archive.file_.seekg(static_cast<std::streamoff>(archive.offset_ + at));
            archive.file_.read(static_cast<char *>(into), static_cast<std::streamsize>(count));
            return static_cast<size_t>(archive.file_.gcount());
        };
        zip_.m_pIO_opaque = this;
        if (!mz_zip_reader_init(&zip_, size_, 0))
            malformed(error_text());
    }
    ~Archive() { mz_zip_reader_end(&zip_); }
    Archive(const Archive &) = delete;
    Archive &operator=(const Archive &) = delete;

    [[nodiscard]] std::string error_text() {
        return mz_zip_get_error_string(mz_zip_get_last_error(&zip_));
    }
    [[nodiscard]] mz_uint count() { return mz_zip_reader_get_num_files(&zip_); }
    [[nodiscard]] mz_zip_archive_file_stat stat(mz_uint index) {
        mz_zip_archive_file_stat result;
        if (!mz_zip_reader_file_stat(&zip_, index, &result))
            malformed(error_text());
        return result;
    }
    mz_zip_archive zip_{};

  private:
    std::ifstream file_;
    std::uint64_t offset_{};
    std::uint64_t size_{};
};

struct Entry {
    mz_uint index{};
    std::uint64_t size{};
};

// Every archive entry by name; the manifest itself is included.
std::map<std::string, Entry> entries(Archive &archive) {
    std::map<std::string, Entry> result;
    std::set<std::string> seen;
    if (archive.count() > max_package_files + 1)
        malformed("too many files");
    std::uint64_t total = 0;
    for (mz_uint i = 0; i < archive.count(); ++i) {
        const auto info = archive.stat(i);
        const std::string path = info.m_filename;
        // The upper half holds the Unix mode when the archive has one.
        const auto type = (info.m_external_attr >> 16U) & 0170000U;
        if (info.m_is_directory || info.m_is_encrypted || !info.m_is_supported ||
            (type != 0 && type != 0100000U))
            malformed("entry is not a plain file: " + path);
        if (!safe_path(path))
            malformed("unsafe file name: " + path);
        if (!seen.insert(folded(path)).second)
            malformed("duplicate file name: " + path);
        if (info.m_uncomp_size > max_unpacked_size - total)
            malformed("the contents are too large");
        total += info.m_uncomp_size;
        result.emplace(path, Entry{i, info.m_uncomp_size});
    }
    // "a" and "a/b" cannot both exist.
    for (const auto &path : seen)
        for (auto slash = path.find('/'); slash != std::string::npos;
             slash = path.find('/', slash + 1))
            if (seen.contains(path.substr(0, slash)))
                malformed("file used as a folder: " + path);
    return result;
}

} // namespace

std::string_view name(Component component) noexcept {
    return component == Component::game       ? "game"
           : component == Component::launcher ? "launcher"
                                              : "assets";
}

std::optional<Component> parse_component(std::string_view text) noexcept {
    if (text == "game")
        return Component::game;
    if (text == "launcher")
        return Component::launcher;
    return std::nullopt;
}

std::uint64_t Manifest::installed_size() const noexcept {
    std::uint64_t total = 0;
    for (const auto &file : files)
        total += file.size;
    return total;
}

std::string Manifest::program() const {
    std::string result =
        component == Component::game ? "mini-car-racing" : "mini-car-racing-launcher";
    if (target.starts_with("windows"))
        result += ".exe";
    return result;
}

std::string Manifest::archive() const {
    return component == Component::assets
               ? "assets-" + asset.name + '-' + version + ".zip"
               : std::string(name(component)) + '-' + version + '-' + target + ".zip";
}

bool safe_path(std::string_view path) {
    if (path.empty() || path.size() > 240 || path.front() == '/')
        return false;
    static constexpr std::array reserved{"con",  "prn",  "aux",  "nul",  "com0", "com1",
                                         "com2", "com3", "com4", "com5", "com6", "com7",
                                         "com8", "com9", "lpt0", "lpt1", "lpt2", "lpt3",
                                         "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    while (true) {
        const auto slash = path.find('/');
        const auto part = path.substr(0, slash);
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ')
            return false;
        for (const char c : part)
            if (static_cast<unsigned char>(c) < 0x20U || static_cast<unsigned char>(c) > 0x7eU ||
                std::string_view("\\:*?\"<>|").find(c) != std::string_view::npos)
                return false;
        const auto stem = folded(part.substr(0, part.find('.')));
        if (std::ranges::find(reserved, stem) != reserved.end())
            return false;
        if (slash == std::string_view::npos)
            return true;
        path.remove_prefix(slash + 1);
    }
}

Manifest parse_manifest(std::string_view text) {
    try {
        const auto json = parse_json(text);
        if (field<std::uint32_t>(json, "format") != 1)
            throw std::runtime_error("unsupported package format");
        Manifest result;
        const auto kind = field<std::string>(json, "component");
        if (kind == name(Component::assets)) {
            result.component = Component::assets;
            result.asset = asset_field(json);
            result.title = field<std::string>(json, "title");
            result.target = "any";
        } else if (const auto component = parse_component(kind)) {
            result.component = *component;
            result.target = field<std::string>(json, "target");
        } else {
            throw std::runtime_error("unknown component");
        }
        result.version = field<std::string>(json, "version");
        result.revision = field_or<std::string>(json, "revision", "");
        result.min_launcher = field_or<std::string>(json, "min_launcher", "0.0.0");
        result.profile_schema =
            static_cast<int>(field_or<std::uint32_t>(json, "profile_schema", 1));
        if (!SemVer::parse(result.version) || !SemVer::parse(result.min_launcher))
            throw std::runtime_error("the version is not a release number");
        if (json.contains("lan")) {
            result.lan.rules = field<std::uint32_t>(json["lan"], "rules");
            result.lan.protocol = field<std::uint32_t>(json["lan"], "protocol");
        }
        if (json.contains("features")) {
            result.features_declared = true;
            result.features = feature_keys(json);
        }
        const auto files = field<Json>(json, "files");
        if (!files.is_array() || files.empty() || files.size() > max_package_files)
            throw std::runtime_error("invalid file list");
        std::set<std::string> seen;
        std::uint64_t total = 0;
        for (const auto &entry : files) {
            PackageFile file{field<std::string>(entry, "path"), field<std::uint64_t>(entry, "size"),
                             field<std::string>(entry, "sha256"),
                             entry.contains("executable") && field<bool>(entry, "executable")};
            if (!safe_path(file.path) || !seen.insert(folded(file.path)).second ||
                folded(file.path) == manifest_name || !is_sha256(file.sha256) ||
                file.size > max_unpacked_size - total)
                throw std::runtime_error("invalid entry for " + file.path);
            total += file.size;
            result.files.push_back(std::move(file));
        }
        if (result.component == Component::assets) {
            if (std::ranges::any_of(result.files, &PackageFile::executable))
                throw std::runtime_error("an asset package holds no programs");
            if (result.title.empty() || result.title.size() > 100)
                throw std::runtime_error("invalid title");
            return result;
        }
        const auto program = result.program();
        if (std::ranges::none_of(result.files, [&](const PackageFile &file) {
                return file.path == program && file.executable;
            }))
            throw std::runtime_error("the package does not contain " + program);
        return result;
    } catch (const LauncherError &) {
        throw;
    } catch (const std::exception &error) {
        malformed(std::string("manifest.json: ") + error.what());
    }
}

std::string format_manifest(const Manifest &manifest) {
    Json files = Json::array();
    for (const auto &file : manifest.files) {
        Json entry{{"path", file.path}, {"size", file.size}, {"sha256", file.sha256}};
        if (file.executable)
            entry["executable"] = true;
        files.push_back(std::move(entry));
    }
    if (manifest.component == Component::assets)
        return Json{{"format", 1},
                    {"component", name(manifest.component)},
                    {"name", manifest.asset.name},
                    {"layout", manifest.asset.layout},
                    {"title", manifest.title},
                    {"version", manifest.version},
                    {"files", std::move(files)}}
                   .dump(2) +
               '\n';
    Json json{{"format", 1},
              {"component", name(manifest.component)},
              {"version", manifest.version},
              {"revision", manifest.revision},
              {"target", manifest.target},
              {"min_launcher", manifest.min_launcher},
              {"files", std::move(files)}};
    if (manifest.component == Component::game) {
        json["profile_schema"] = manifest.profile_schema;
        json["lan"] = {{"rules", manifest.lan.rules}, {"protocol", manifest.lan.protocol}};
        if (manifest.features_declared || !manifest.features.empty())
            json["features"] = manifest.features;
    }
    return json.dump(2) + '\n';
}

Manifest read_package(const PackageSource &source) {
    Archive archive(source);
    const auto stored = entries(archive);
    const auto at = stored.find(std::string(manifest_name));
    if (at == stored.end() || at->second.size > max_manifest_size)
        malformed("no manifest.json");
    std::string text(static_cast<std::size_t>(at->second.size), '\0');
    if (!mz_zip_reader_extract_to_mem(&archive.zip_, at->second.index, text.data(), text.size(), 0))
        malformed("manifest.json: " + archive.error_text());
    auto manifest = parse_manifest(text);
    if (stored.size() != manifest.files.size() + 1)
        malformed("files do not match the manifest");
    for (const auto &file : manifest.files) {
        const auto entry = stored.find(file.path);
        if (entry == stored.end() || entry->second.size != file.size)
            malformed("files do not match the manifest: " + file.path);
    }
    return manifest;
}

void extract_package(const PackageSource &source, const Manifest &manifest,
                     const fs::path &directory, ProgressSink &progress) {
    Archive archive(source);
    const auto stored = entries(archive);
    if (!fs::create_directory(directory))
        throw LauncherError(LauncherError::Kind::other, "A working folder already exists.",
                            platform::utf8(directory));
    try {
        std::uint64_t done = 0;
        for (const auto &file : manifest.files) {
            progress.advance(done);
            const auto entry = stored.find(file.path);
            if (entry == stored.end() || entry->second.size != file.size)
                malformed("missing " + file.path);
            std::vector<std::byte> bytes(static_cast<std::size_t>(file.size));
            // miniz also checks the entry's CRC and that the output fits.
            if (!mz_zip_reader_extract_to_mem(&archive.zip_, entry->second.index, bytes.data(),
                                              bytes.size(), 0) &&
                !bytes.empty())
                malformed(file.path + ": " + archive.error_text());
            if (sha256_hex(bytes) != file.sha256)
                malformed("wrong hash: " + file.path);
            const auto target = directory / platform::from_utf8(file.path);
            fs::create_directories(target.parent_path());
            platform::write_durable(target, bytes);
            if (file.executable)
                fs::permissions(
                    target, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                    fs::perm_options::add);
            done += file.size;
        }
        // The manifest makes the installed version verifiable on its own.
        platform::write_durable(directory / manifest_name, format_manifest(manifest));
        platform::sync_directory(directory);
        progress.advance(done);
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(directory, ignored);
        throw;
    }
}

std::vector<std::string> damaged_files(const Manifest &manifest, const fs::path &directory,
                                       ProgressSink &progress) {
    std::vector<std::string> result;
    // manifest.json is outside its own file list. Repair must also restore
    // lost capabilities if an older launcher rewrote the unpacked manifest.
    try {
        const auto saved = platform::read_text(directory / manifest_name, max_manifest_size);
        if (!saved || format_manifest(parse_manifest(*saved)) != format_manifest(manifest))
            result.emplace_back(manifest_name);
    } catch (const std::exception &) {
        result.emplace_back(manifest_name);
    }
    std::uint64_t done = 0;
    for (const auto &file : manifest.files) {
        const auto path = directory / platform::from_utf8(file.path);
        std::error_code error;
        const auto status = fs::symlink_status(path, error);
        bool good = fs::is_regular_file(status) && fs::file_size(path, error) == file.size;
        if (good) {
            try {
                good = platform::hash_file(path) == file.sha256;
            } catch (const platform::FileError &) {
                good = false;
            }
        }
#ifndef _WIN32
        if (good && file.executable &&
            (status.permissions() & fs::perms::owner_exec) == fs::perms::none)
            good = false;
#endif
        if (!good)
            result.push_back(file.path);
        progress.advance(done += file.size);
    }
    return result;
}

namespace {

void measure(const fs::path &folder, std::vector<PackageFile> &files) {
    for (auto &file : files) {
        const auto path = folder / platform::from_utf8(file.path);
        if (!fs::is_regular_file(fs::symlink_status(path)))
            throw std::runtime_error("not a plain file: " + platform::utf8(path));
        file.size = fs::file_size(path);
        file.sha256 = *platform::hash_file(path);
    }
    std::ranges::sort(files, {}, &PackageFile::path);
}

} // namespace

std::vector<PackageFile> list_files(const fs::path &folder) {
    std::vector<PackageFile> files;
    for (const auto &entry : fs::recursive_directory_iterator(folder)) {
        if (entry.is_directory() && !entry.is_symlink())
            continue;
        auto path = platform::utf8(entry.path().lexically_relative(folder));
        std::ranges::replace(path, '\\', '/'); // Windows separators
        if (path != manifest_name)
            files.push_back({path, 0, {}, false});
    }
    measure(folder, files);
    return files;
}

void write_package(const fs::path &folder, Manifest manifest, const fs::path &output) {
    if (manifest.files.empty()) {
        manifest.files = list_files(folder);
        if (manifest.component != Component::assets)
            for (auto &file : manifest.files)
                file.executable = file.path == manifest.program();
    } else {
        measure(folder, manifest.files);
    }
    const auto text = format_manifest(manifest);
    (void)parse_manifest(text); // refuse to publish what a client would reject

    mz_zip_archive zip{};
    const auto close = [](mz_zip_archive *archive) { mz_zip_writer_end(archive); };
    if (!mz_zip_writer_init_heap(&zip, 0, 1U << 20U))
        throw std::runtime_error("out of memory");
    const std::unique_ptr<mz_zip_archive, decltype(close)> guard(&zip, close);
    const auto add = [&](const std::string &path, const void *data, std::size_t size) {
        if (!mz_zip_writer_add_mem(&zip, path.c_str(), data, size, MZ_BEST_COMPRESSION))
            throw std::runtime_error("could not add " + path);
    };
    add(std::string(manifest_name), text.data(), text.size());
    for (const auto &file : manifest.files) {
        const auto bytes =
            platform::read_file(folder / platform::from_utf8(file.path), max_unpacked_size);
        if (!bytes)
            throw std::runtime_error("could not read " + file.path);
        add(file.path, bytes->data(), bytes->size());
    }
    void *memory = nullptr;
    std::size_t size = 0;
    if (!mz_zip_writer_finalize_heap_archive(&zip, &memory, &size))
        throw std::runtime_error("could not finish the archive");
    const std::unique_ptr<void, decltype(&mz_free)> owned(memory, mz_free);
    platform::write_durable(output, std::span(static_cast<const std::byte *>(memory), size));
    (void)read_package({output});
}

} // namespace mcr::launcher
