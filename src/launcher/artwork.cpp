#include "mcr/launcher/artwork.hpp"

#include "json.hpp"

#include "mcr/platform/files.hpp"

#include <algorithm>
#include <fstream>
#include <utility>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {

std::string joined(const std::vector<std::string> &keys) {
    std::string result;
    for (const auto &key : keys) result += (result.empty() ? "" : ",") + key;
    return result;
}

} // namespace

Artwork::~Artwork() { end(); }

void Artwork::use(fs::path program, fs::path logs, int scale) {
    logs_ = std::move(logs);
    if (program == program_ && scale == scale_) return;
    // Another size is another amount of work, which the player starts again.
    if (scale != scale_ || program.empty()) again_.reset();
    order_.reset();
    end();
    program_ = std::move(program);
    scale_ = scale;
    known_ = false;
    groups_.clear();
    samples_.clear(), ++samples_version_;
    problem_.clear();
}

void Artwork::start(Task task, std::vector<std::string> arguments) {
    end();
    static unsigned serial = 0;
    std::error_code error;
    fs::create_directories(logs_, error);
    output_ = logs_ / ("art-" + std::to_string(platform::process_id()) + '-' +
                       std::to_string(++serial) + ".log");
    arguments.insert(arguments.end(), {"--art-scale", std::to_string(scale_)});
    heard_ = 0, ended_ = false;
    try {
        process_ = platform::Process::start({program_, arguments, program_.parent_path(), output_});
        task_ = task;
    } catch (const platform::FileError &) {
        problem_ = "The game program could not be started to make artwork.";
        task_ = Task::none;
    }
}

void Artwork::end() {
    if (process_) {
        if (!process_->poll()) process_->kill(); // finished pictures are safe on disk
        process_.reset();
    }
    if (!output_.empty()) {
        std::error_code error;
        fs::remove(output_, error);
        output_.clear();
    }
    task_ = Task::none;
}

void Artwork::look() {
    if (!available()) return;
    if (task_ != Task::none || held_) {
        look_wanted_ = true;
        return;
    }
    look_wanted_ = false;
    start(Task::looking, {"--art", "status"});
}

void Artwork::show_samples() {
    if (!available() || held_ || task_ != Task::none) return;
    problem_.clear();
    new_samples_.clear();
    start(Task::sampling, {"--art", "samples"});
}

void Artwork::make(std::vector<std::string> groups, Device device) {
    if (!available() || groups.empty()) return;
    problem_.clear();
    order_ = Order{std::move(groups), device};
    if (held_) {
        again_ = std::exchange(order_, std::nullopt);
        return;
    }
    progress_ = {};
    start(Task::making, {"--art", "make", "--art-groups", joined(order_->groups), "--art-backend",
                         device == Device::graphics    ? "graphics"
                         : device == Device::processor ? "processor"
                                                       : "auto",
                         "--art-parent", std::to_string(platform::process_id())});
}

void Artwork::stop() {
    again_.reset();
    if (task_ != Task::making) return;
    order_.reset();
    end();
    look();
}

void Artwork::remove(std::vector<std::string> groups) {
    if (!available() || held_ || task_ == Task::making || groups.empty()) return;
    problem_.clear();
    start(Task::removing, {"--art", "remove", "--art-groups", joined(groups)});
}

void Artwork::hold(bool busy) {
    if (busy == held_) return;
    held_ = busy;
    if (busy) {
        if (task_ == Task::making) again_ = std::exchange(order_, std::nullopt);
        else if (task_ != Task::none) look_wanted_ = true;
        end();
    } else if (again_) {
        const auto order = *std::exchange(again_, std::nullopt);
        make(order.groups, order.device);
    } else if (look_wanted_) {
        look();
    }
}

void Artwork::update() {
    if (!process_) return;
    // Ended first, then read: the last lines are never missed.
    const auto code = process_->poll();
    read();
    if (!code) return;
    const auto task = task_;
    if (!ended_ && problem_.empty() && task != Task::looking && task != Task::removing)
        problem_ = task == Task::sampling
                       ? "The game could not make the comparison pictures."
                       : "Making artwork ended unexpectedly. What is finished is kept.";
    if (task == Task::looking && !known_ && problem_.empty())
        problem_ = "The game could not say which artwork exists.";
    process_.reset();
    end();
    if (task == Task::making) order_.reset();
    if (task == Task::making || task == Task::removing || look_wanted_) look();
}

void Artwork::read() {
    std::ifstream file(output_, std::ios::binary);
    if (!file || !file.seekg(static_cast<std::streamoff>(heard_))) return;
    std::string line;
    while (std::getline(file, line)) {
        if (file.eof()) return; // the rest of this line is still to come
        heard_ += line.size() + 1U;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() != '{') continue; // a driver may print, too
        try {
            hear(line);
        } catch (const std::exception &) {
            // One damaged or unknown message must not end the work.
        }
    }
}

std::string Artwork::title_of(const std::string &key) const {
    const auto found = std::ranges::find(groups_, key, &Group::key);
    return found == groups_.end() ? key : found->title;
}

void Artwork::hear(std::string_view line) {
    const auto json = parse_json(line);
    const auto event = field<std::string>(json, "event");
    if (event == "status") {
        std::vector<Group> groups;
        for (const auto &entry : field<Json>(json, "groups"))
            groups.push_back({field<std::string>(entry, "key"), field<std::string>(entry, "title"),
                              field<std::uint64_t>(entry, "entries"),
                              field<std::uint64_t>(entry, "current"),
                              field<std::uint64_t>(entry, "outdated"),
                              field<std::uint64_t>(entry, "bytes"),
                              field<std::uint64_t>(entry, "pixels_left"),
                              field<std::uint64_t>(entry, "bytes_left")});
        groups_ = std::move(groups);
        free_ = field<std::uint64_t>(json, "free");
        known_ = true;
    } else if (event == "device") {
        device_ = field<std::string>(json, "name");
        device_note_ = field_or<std::string>(json, "note", "");
    } else if (event == "plan") {
        progress_.total = field<std::uint64_t>(json, "pixels");
        free_ = field<std::uint64_t>(json, "free");
    } else if (event == "progress") {
        progress_.group = title_of(field<std::string>(json, "group"));
        progress_.done = std::min(field<std::uint64_t>(json, "pixels"), progress_.total);
        const auto seconds = field<double>(json, "seconds");
        if (seconds > 5 && progress_.done)
            progress_.left = std::chrono::seconds(static_cast<std::int64_t>(
                seconds * static_cast<double>(progress_.total - progress_.done) /
                static_cast<double>(progress_.done)));
    } else if (event == "done") {
        const auto key = field<std::string>(json, "group");
        for (auto &group : groups_)
            if (group.key == key && group.current < group.entries) {
                ++group.current;
                group.bytes += field<std::uint64_t>(json, "bytes");
            }
    } else if (event == "sample") {
        new_samples_.push_back({field<std::string>(json, "title"),
                                platform::from_utf8(field<std::string>(json, "before")),
                                platform::from_utf8(field<std::string>(json, "after"))});
    } else if (event == "problem") {
        const auto code = field_or<std::string>(json, "code", "");
        problem_ = code == "no-space" ? "The disk is full. Free some space and go on: what is "
                                        "finished is kept."
                   : code == "busy"   ? "Another program is already making enhanced artwork."
                                      : "Some artwork could not be made (" +
                                          field<std::string>(json, "reason") +
                                          "). The original is shown in its place.";
    } else if (event == "end") {
        ended_ = true;
        if (task_ == Task::sampling) samples_ = std::move(new_samples_), ++samples_version_;
    }
}

} // namespace mcr::launcher
