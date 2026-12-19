// The player's files inside an ISO image: what is accepted, what is refused
// and that the image itself is only read.
#include "fixtures.hpp"
#include "iso_image.hpp"

#include "mcr/launcher/iso9660.hpp"

#include <random>

using namespace fixture;
using Kind = LauncherError::Kind;
namespace iso = iso9660;

namespace {

IsoNode dat(std::string data = dat_bytes) { return {"datfile.dat", "DATFILE.DAT", data, {}, {}}; }
IsoNode exe(std::string data = exe_bytes) {
    return {"AsphaltDuell.exe", "ASPHAL~1.EXE", data, {}, {}};
}
IsoNode in_folder(const std::string &name, std::vector<IsoNode> children) {
    return {name, name, {}, std::move(children), true};
}
IsoNode other(const std::string &name) { return {name, name, "another file", {}, {}}; }

// A record field of one file, changed on its way into the image.
IsoOptions with(const std::string &name, std::size_t at, unsigned value) {
    return {true, [=](const IsoNode &node, std::string &record) {
                if (node.name == name)
                    record[at] = static_cast<char>(value);
            }};
}

iso::Error::Kind image_error(const std::string &bytes) {
    try {
        const MemoryReader reader(bytes);
        const iso::Image image(reader);
        (void)image.list(image.root());
    } catch (const iso::Error &error) {
        return error.kind;
    }
    check(false, "the image was accepted");
    return {};
}

} // namespace

int main() {
    const Folder folder("mcr-image");
    const auto data = rules();
    const auto image = [&](const std::string &name, const std::string &bytes) {
        const auto path = folder.path / platform::from_utf8(name);
        put(path, bytes);
        return path;
    };
    const auto accepts = [&](const std::string &name, const std::string &bytes) {
        const auto path = image(name, bytes);
        try {
            const auto found = find_originals(data, path);
            const auto holds = [&](const SourceFile &file, const std::string &expected) {
                return file.file == path && bytes.substr(file.offset, file.size) == expected;
            };
            check(found.source == path && holds(found.dat, dat_bytes) &&
                      holds(found.executable, exe_bytes),
                  name + ": the two files");
        } catch (const LauncherError &error) {
            check(false, name + ": " + error.what() + " / " + error.detail);
        }
        return path;
    };
    const auto refused = [&](Kind kind, const std::string &name, const std::string &bytes,
                             std::string_view says) {
        const auto path = image(name, bytes);
        refuses(kind, name, [&] {
            try {
                (void)find_originals(data, path);
            } catch (const LauncherError &error) {
                check(std::string_view(error.what()).find(says) != std::string_view::npos,
                      name + " says: " + error.what());
                throw;
            }
        });
    };

    // Accepted layouts. The primary names of the first are cut to 8.3.
    const auto good = IsoWriter::write({exe(), other("AUTORUN.INF"), dat()});
    const auto disc = accepts("Asphalt é.iso", good);
    accepts("no extension", good);
    auto long_name = exe();
    long_name.short_name = "ASPHALTDUELL.EXE";
    accepts("primary names.iso", IsoWriter::write({long_name, dat()}, {false, {}}));
    accepts("data folder.iso", IsoWriter::write({in_folder("DIRECTX", {other("D3D.INF")}),
                                                 in_folder("Data", {exe(), dat()})}));
    std::vector<IsoNode> crowd;
    for (int i = 0; i < 120; ++i)
        crowd.push_back(other("FILE" + std::to_string(i) + ".TXT"));
    crowd.push_back(exe());
    crowd.push_back(dat());
    accepts("long list.iso", IsoWriter::write(crowd));
    accepts("folder with a game file's name.iso",
            IsoWriter::write({in_folder("datfile.dat", {}), exe(), dat()}));
    {
        // What follows the two files may be missing.
        auto cut = IsoWriter::write({exe(), dat(), other("MANUAL.PDF")});
        const MemoryReader reader(cut);
        for (const auto &entry : iso::Image(reader).list(iso::Image(reader).root()))
            check(entry.offset + entry.size <= cut.size(), entry.name + " lies in the image");
        accepts("trailing bytes.iso", cut + std::string(5000, 'x'));
    }

    // Refused when chosen, each with its own reason.
    refused(Kind::unsupported_data, "text.iso", "not a disc", "not an ISO disc image");
    refused(Kind::unsupported_data, "empty.iso", "", "not an ISO disc image");
    refused(Kind::unsupported_data, "zeros.iso", std::string(100'000, '\0'),
            "not an ISO disc image");
    {
        std::string raw; // 2352-byte sectors, as in BIN/CUE
        for (std::size_t at = 0; at < good.size(); at += IsoWriter::sector)
            raw +=
                std::string(16, '\1') + good.substr(at, IsoWriter::sector) + std::string(288, '\2');
        refused(Kind::unsupported_data, "raw.bin", raw, "BIN/CUE");
    }
    refused(Kind::unsupported_data, "cut in a file.iso", good.substr(0, 40 * IsoWriter::sector),
            "incomplete");
    refused(Kind::unsupported_data, "cut in the list.iso", good.substr(0, 17 * 2048 + 100),
            "incomplete");
    refused(Kind::missing_source, "other disc.iso", IsoWriter::write({other("SETUP.EXE")}),
            "not found here");
    refused(Kind::missing_source, "deep.iso",
            IsoWriter::write({in_folder("BACKUP", {exe(), dat()})}), "not found here");
    refused(Kind::missing_source, "no dat.iso", IsoWriter::write({exe()}),
            "datfile.dat is missing");
    refused(Kind::missing_source, "no exe.iso", IsoWriter::write({dat()}),
            "AsphaltDuell.exe is missing");
    refused(Kind::unsupported_data, "shortened names.iso",
            IsoWriter::write({exe(), dat()}, {false, {}}), "Open it with");
    refused(Kind::unsupported_data, "short file.iso",
            IsoWriter::write({exe(), dat(dat_bytes.substr(1))}), "not the supported edition");
    refused(Kind::unsupported_data, "oversized file.iso",
            IsoWriter::write({exe(), dat(dat_bytes + "x")}), "not the supported edition");
    refused(Kind::unsupported_data, "oversized entry.iso",
            IsoWriter::write({exe(), dat()}, with("datfile.dat", 13, 0xFF)),
            "not the supported edition");
    refused(Kind::unsupported_data, "two spellings.iso",
            IsoWriter::write({exe(), dat(), {"DATFILE.DAT", "DATFILE2.DAT", dat_bytes, {}, {}}}),
            "more than once");
    refused(Kind::unsupported_data, "several extents.iso",
            IsoWriter::write({exe(), dat()}, with("datfile.dat", 25, 0x80)), "Open it with");
    refused(Kind::unsupported_data, "interleaved.iso",
            IsoWriter::write({exe(), dat()}, with("datfile.dat", 26, 1)), "Open it with");
    refused(Kind::unsupported_data, "far away.iso",
            IsoWriter::write({exe(), dat()}, with("datfile.dat", 5, 0xFF)), "incomplete");
    refused(Kind::unsupported_data, "broken record.iso",
            IsoWriter::write({exe(), dat()}, with("datfile.dat", 0, 5)), "is damaged");
    {
        auto small_blocks = good;
        small_blocks[16 * 2048 + 129] = 2; // 512 bytes
        refused(Kind::unsupported_data, "small blocks.iso", small_blocks, "Open it with");
        auto endless = good;
        for (std::size_t i = 18; i < 100; ++i)
            endless.replace(i * 2048, 2048, good.substr(17 * 2048, 2048));
        check(image_error(endless) == iso::Error::Kind::damaged, "endless descriptors");
        auto vast = good;
        vast[17 * 2048 + 156 + 13] = 0x7F; // the root folder's size
        check(image_error(vast) == iso::Error::Kind::unsupported, "vast folder");
    }
    refuses(Kind::missing_source, "an image that is gone",
            [&] { (void)find_originals(data, folder.path / "gone.iso"); });

    // Import: exact bytes, and the image stays as it was.
    ProgressSink progress;
    const auto root = folder.path / "installed";
    fs::create_directories(root);
    const auto installation = Installation::create(root);
    const auto stored = [&](const char *name) {
        return get(installation.paths().original() / name);
    };
    const auto absent = [&] {
        return !fs::exists(installation.paths().original() / "datfile.dat") &&
               !fs::exists(installation.paths().original() / "AsphaltDuell.exe");
    };
    {
        auto wrong = dat_bytes;
        wrong[4321] ^= 1;
        const auto modified =
            find_originals(data, image("modified.iso", IsoWriter::write({exe(), dat(wrong)})));
        refuses(Kind::unsupported_data, "modified contents",
                [&] { import_originals(data, modified, installation, progress); });
        check(absent(), "nothing is kept of a modified file");

        const auto path = image("leaves.iso", good);
        const auto found = find_originals(data, path);
        fs::resize_file(path, found.dat.offset + 1000);
        refuses(Kind::missing_source, "an image that shrank",
                [&] { import_originals(data, found, installation, progress); });
        fs::remove(path);
        refuses(Kind::missing_source, "an image that was unplugged",
                [&] { import_originals(data, found, installation, progress); });
        check(absent(), "nothing is kept of a failed copy");

        ProgressSink cancelled;
        cancelled.cancel();
        bool stopped = false;
        try {
            import_originals(data, find_originals(data, disc), installation, cancelled);
        } catch (const Cancelled &) {
            stopped = true;
        }
        check(stopped && absent(), "cancelled");
    }
    fs::permissions(disc, fs::perms::owner_read);
    const auto changed = fs::last_write_time(disc);
    import_originals(data, find_originals(data, disc), installation, progress);
    check(stored("datfile.dat") == dat_bytes && stored("AsphaltDuell.exe") == exe_bytes,
          "both files are stored");
    check(get(disc) == good && fs::last_write_time(disc) == changed, "the image is untouched");

    // Damage anywhere in the lists ends in a reason, never outside the image.
    std::mt19937 random(19);
    for (int turn = 0; turn < 20'000; ++turn) {
        auto bytes = good;
        for (int i = 0; i < 4; ++i) {
            const auto at =
                i % 2 ? 16 * 2048 + random() % (3 * 2048) : bytes.size() - 1 - random() % 2048;
            bytes[at] = static_cast<char>(random());
        }
        try {
            const MemoryReader reader(bytes);
            const iso::Image damaged(reader);
            for (const auto &entry : damaged.list(damaged.root()))
                if (entry.folder)
                    (void)damaged.list(entry);
        } catch (const iso::Error &) {
        }
    }
    return failures ? 1 : 0;
}
