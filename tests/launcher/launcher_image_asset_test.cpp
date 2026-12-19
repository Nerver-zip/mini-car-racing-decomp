// Import from the owner's own disc image with the canonical rules. Skips (77)
// when it is not there. The image is only read.
#include "fixtures.hpp"

using namespace fixture;

int main(int argc, char **argv) {
    const fs::path image = argc > 1 ? platform::from_utf8(argv[1]) : fs::path();
    std::error_code error;
    if (!fs::is_regular_file(image, error)) {
        std::cout << "SKIP: no local disc image at " << platform::utf8(image) << '\n';
        return 77;
    }
    const Folder folder("mcr-image-asset");
    const auto &canonical = canonical_rules();
    const auto size = fs::file_size(image);
    const auto changed = fs::last_write_time(image);
    try {
        const auto found = find_originals(canonical, image);
        std::cout << "datfile.dat: " << found.dat.size << " bytes at " << found.dat.offset
                  << "\nAsphaltDuell.exe: " << found.executable.size << " bytes at "
                  << found.executable.offset << '\n';
        const auto root = folder.path / "installed";
        fs::create_directories(root);
        const auto installation = Installation::create(root);
        ProgressSink progress;
        import_originals(canonical, found, installation, progress);
        // Hashed again here, apart from the import's own check.
        for (const auto &file : {canonical.dat, canonical.executable}) {
            const auto stored = installation.paths().original() / file.name;
            const auto hash = platform::hash_file(stored).value_or("");
            check(hash == file.sha256, std::string(file.name) + " has the canonical hash");
            std::cout << file.name << ": " << hash << '\n';
        }
        canonical.validate(installation.paths(), folder.path / "user");
    } catch (const LauncherError &failure) {
        check(false, std::string(failure.what()) + " / " + failure.detail);
    }
    check(fs::file_size(image) == size && fs::last_write_time(image) == changed,
          "the image is untouched");
    return failures ? 1 : 0;
}
