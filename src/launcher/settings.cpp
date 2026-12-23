#include "mcr/launcher/settings.hpp"

#include "json.hpp"

#include "mcr/launcher/installation.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>

namespace mcr::launcher {

Settings parse_settings(std::string_view text) {
    Settings result;
    try {
        const auto json = parse_json(text);
        result.text_scale = std::clamp(
            static_cast<int>(field_or<std::uint32_t>(json, "text_scale", 100)), 100, 200);
        result.high_contrast = field_or(json, "high_contrast", false);
        result.reduced_motion = field_or(json, "reduced_motion", false);
        result.keep_open = field_or(json, "keep_open", true);
        result.check_on_start = field_or(json, "check_on_start", true);
        result.artwork_device =
            static_cast<int>(field_or<std::uint32_t>(json, "artwork_device", 0) % 3U);
        result.channel = parse_channel(field_or<std::string>(json, "channel", "stable"))
                             .value_or(Channel::stable);
        if (json.contains("installations"))
            for (const auto &entry : field<Json>(json, "installations"))
                if (entry.is_string() && result.installations.size() < 16)
                    result.installations.push_back(entry.get<std::string>());
        return result;
    } catch (const std::exception &) {
        return {};
    }
}

std::string format_settings(const Settings &settings) {
    return Json{{"text_scale", settings.text_scale},
                {"high_contrast", settings.high_contrast},
                {"reduced_motion", settings.reduced_motion},
                {"keep_open", settings.keep_open},
                {"check_on_start", settings.check_on_start},
                {"artwork_device", settings.artwork_device},
                {"channel", name(settings.channel)},
                {"installations", settings.installations}}
               .dump(2) +
           '\n';
}

std::filesystem::path settings_file(const std::filesystem::path &user_dir) {
    return user_dir / "launcher.json";
}

Settings load_settings(const std::filesystem::path &user_dir) {
    return parse_settings(platform::read_text(settings_file(user_dir), 256U * 1024U).value_or(""));
}

void save_settings(const std::filesystem::path &user_dir, const Settings &settings) {
    std::filesystem::create_directories(user_dir);
    platform::write_durable(settings_file(user_dir), std::string_view(format_settings(settings)));
}

void remember_installation(Settings &settings, const std::filesystem::path &root) {
    const auto text = platform::utf8(root);
    auto &list = settings.installations;
    std::erase_if(list, [&](const std::string &entry) {
        return entry == text || !Installation::present(platform::from_utf8(entry));
    });
    list.insert(list.begin(), text);
}

} // namespace mcr::launcher
