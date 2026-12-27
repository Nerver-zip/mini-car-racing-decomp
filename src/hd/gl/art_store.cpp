#include "mcr/hd/art_store.hpp"

#include "mcr/hd/art_maker.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace mcr::hd {
namespace {

ImageData described(const ArtPicture &picture, bool repeats) {
    return {picture.format, static_cast<int>(picture.width), static_cast<int>(picture.height),
            static_cast<int>(picture.levels), picture.bytes, repeats};
}

ArtPicture original_page(CourseArt &art, Rect area) {
    constexpr int m = CourseArt::page_margin;
    const Rect wanted{area.x - m, area.y - m, area.width + 2 * m, area.height + 2 * m};
    const auto image = art.decode(wanted, CourseColors::game);
    ArtPicture page{PixelFormat::rgb565, static_cast<std::uint32_t>(image.width),
                    static_cast<std::uint32_t>(image.height), 1U, {}};
    page.bytes.reserve(image.rgb.size() / 3U * 2U);
    for (std::size_t i = 0; i + 2U < image.rgb.size(); i += 3U) {
        const unsigned word = image.rgb[i] >> 3U << 11U | image.rgb[i + 1U] >> 2U << 5U |
                              image.rgb[i + 2U] >> 3U;
        page.bytes.push_back(static_cast<std::byte>(word & 255U));
        page.bytes.push_back(static_cast<std::byte>(word >> 8U));
    }
    return page;
}

} // namespace

ArtStore::ArtStore(Painter &painter, ReadEntry read, ArtChoice choice,
                   std::optional<render::PinnedWheelTexture> wheel)
    : painter_(painter), read_(std::move(read)), choice_(std::move(choice)),
      wheel_(std::move(wheel)) {}

ArtStore::~ArtStore() {
    for (auto &[resource, entry] : entries_)
        for (auto &image : entry.images) Painter::release(image);
}

std::optional<ArtFile> ArtStore::enhanced_file(std::size_t resource,
                                               std::span<const std::byte> source,
                                               std::size_t pictures) {
    if (!choice_.enhanced()) return std::nullopt;
    ArtStamp wanted{static_cast<std::uint32_t>(resource), choice_.scale, sha256(source),
                    choice_.recipe};
    std::string problem = "not generated";
    // Art of another size is better than none, for example while the
    // preferred one is still being made.
    std::vector scales{choice_.scale};
    for (const auto other : {2U, 4U})
        if (other != choice_.scale) scales.push_back(other);
    for (const auto scale : scales) try {
            wanted.scale = scale;
            const auto path = art_file_path(choice_.cache, wanted);
            std::error_code error;
            if (!std::filesystem::exists(path, error)) continue;
            ArtFile file(path);
            if (!(file.stamp() == wanted))
                problem = "made from other game files or settings";
            else if (file.entries().size() != pictures)
                problem = "has another number of pictures";
            else
                return file;
        } catch (const std::exception &error) {
            problem = error.what();
        }
    std::cerr << "hd_art=original resource=" << resource << " reason=" << problem << '\n';
    report_.missing.emplace(resource, std::move(problem));
    return std::nullopt;
}

std::optional<ArtFile> ArtStore::own_course(const std::filesystem::path &path,
                                            std::span<const std::byte> source,
                                            std::size_t pictures) {
    if (!choice_.enhanced() || path.empty()) return std::nullopt;
    std::string problem;
    try {
        ArtFile file(path);
        const ArtStamp wanted{static_cast<std::uint32_t>(own_course_art), file.stamp().scale,
                              sha256(source), std::string(own_course_recipe)};
        if (file.stamp() == wanted && file.entries().size() == pictures) return file;
        problem = "made for another version of the course";
    } catch (const std::exception &error) {
        problem = error.what();
    }
    std::cerr << "hd_art=original course=" << path.stem().string() << " reason=" << problem << '\n';
    report_.missing.emplace(own_course_art, std::move(problem));
    return std::nullopt;
}

ArtStore::Entry &ArtStore::load(std::size_t resource) {
    const auto [at, added] = entries_.try_emplace(resource);
    auto &entry = at->second;
    if (!added) return entry;
    if (const auto own = own_.find(resource); own != own_.end()) try {
            const auto picture = own->second.make(choice_.enhanced());
            auto image = painter_.upload(described(picture, false));
            image.w = own->second.width, image.h = own->second.height;
            image.enhanced = image.width > static_cast<int>(image.w);
            entry.images.push_back(image);
            return entry;
        } catch (const std::exception &error) {
            std::cerr << "hd_art=unavailable own=" << resource << " reason=" << error.what()
                      << '\n';
            return entry;
        }
    try {
        const auto bytes = read_(resource);
        const auto pictures = decode_pictures(resource, bytes, wheel_);
        auto file = enhanced_file(resource, bytes, pictures.size());
        for (std::size_t i = 0; i < pictures.size(); ++i) {
            const auto &picture = pictures[i];
            Image image;
            bool enhanced = false;
            if (file) try {
                    image = painter_.upload(described(file->read(i), picture.repeats));
                    enhanced = true;
                } catch (const std::exception &error) {
                    std::cerr << "hd_art=original picture=" << picture.id
                              << " reason=" << error.what() << '\n';
                    report_.missing.emplace(resource, error.what());
                }
            if (!enhanced)
                image = painter_.upload({PixelFormat::rgba8, picture.width, picture.height, 1,
                                         std::as_bytes(std::span(picture.rgba)), picture.repeats});
            ++(enhanced ? report_.enhanced : report_.original);
            image.enhanced = enhanced;
            image.x = static_cast<float>(picture.x), image.y = static_cast<float>(picture.y);
            image.w = static_cast<float>(picture.width);
            image.h = static_cast<float>(picture.height);
            entry.images.push_back(image);
            // Effect names look like 357/<bank offset>/<frame>.
            const auto first = picture.id.find('/'), last = picture.id.rfind('/');
            if (first != last && picture.id.substr(last) == "/0")
                entry.banks[std::stoul(picture.id.substr(first + 1U))] = i;
        }
    } catch (const std::exception &error) {
        std::cerr << "hd_art=unavailable resource=" << resource << " reason=" << error.what()
                  << '\n';
        report_.missing.emplace(resource, error.what());
    }
    return entry;
}

const Image *ArtStore::find(std::size_t resource, std::size_t frame) {
    const auto &images = load(resource).images;
    return frame < images.size() ? &images[frame] : nullptr;
}

std::optional<std::size_t> ArtStore::effect_bank(std::size_t offset) {
    const auto &banks = load(357U).banks;
    const auto found = banks.find(offset);
    return found == banks.end() ? std::nullopt : std::optional{found->second};
}

void ArtStore::add(std::size_t resource, OwnPicture picture) {
    own_.insert_or_assign(resource, std::move(picture));
}

std::size_t ArtStore::count(std::size_t resource) { return load(resource).images.size(); }

CourseGround::CourseGround(ArtStore &store, std::size_t resource,
                           const formats::AsphaltDuellCoursePayloadView &payload,
                           std::span<const std::byte> encoded,
                           const std::optional<std::filesystem::path> &own)
    : painter_(store.painter()), store_(store), resource_(resource) {
    CourseArt art(payload, encoded);
    codes_ = art.mask();
    mask_ = painter_.upload({PixelFormat::rgba4, codes_.area.width, codes_.area.height, 1,
                             std::as_bytes(std::span(codes_.rgba4)), false});
    mask_.x = static_cast<float>(codes_.area.x), mask_.y = static_cast<float>(codes_.area.y);
    for (const auto &area : art.pages()) pages_.push_back({area, State::absent, {}, {}, 0U});
    file_ = own ? store_.own_course(*own, encoded, pages_.size())
                : store_.enhanced_file(resource, encoded, pages_.size());
    const auto count = std::clamp(std::thread::hardware_concurrency(), 2U, 5U) - 1U;
    try {
        for (unsigned i = 0; i < count; ++i)
            workers_.emplace_back([this, own = CourseArt(payload, encoded)]() mutable {
                work(std::move(own));
            });
    } catch (const std::system_error &) {
        if (workers_.empty()) throw;
    }
}

CourseGround::~CourseGround() {
    {
        const std::lock_guard guard(lock_);
        stop_ = true;
    }
    changed_.notify_all();
    for (auto &worker : workers_) worker.join();
    for (auto &page : pages_) Painter::release(page.image);
    Painter::release(mask_);
}

void CourseGround::work(CourseArt art) {
    std::unique_lock guard(lock_);
    while (true) {
        changed_.wait(guard, [&] { return stop_ || !queue_.empty(); });
        if (stop_) return;
        const auto index = queue_.front();
        queue_.pop_front();
        auto &page = pages_[index];
        if (page.state != State::wanted) continue;
        page.state = State::working;
        guard.unlock();
        ArtPicture data;
        bool found = false;
        if (file_) try {
                {
                    const std::lock_guard one(file_lock_);
                    data = file_->read(index);
                }
                data = as_texture(std::move(data));
                found = true;
            } catch (const std::exception &error) {
                std::cerr << "hd_art=original resource=" << resource_ << " page=" << index
                          << " reason=" << error.what() << '\n';
            }
        if (!found) try {
                data = original_page(art, page.area);
            } catch (const std::exception &error) {
                std::cerr << "hd_art=unavailable resource=" << resource_ << " page=" << index
                          << " reason=" << error.what() << '\n';
                data = {PixelFormat::rgb565, 1U, 1U, 1U, std::vector<std::byte>(2U)};
            }
        guard.lock();
        page.data = std::move(data);
        page.state = State::ready;
        changed_.notify_all();
    }
}

void CourseGround::want(std::size_t index, bool first) {
    auto &page = pages_[index];
    if (page.state == State::absent) page.state = State::wanted;
    else if (page.state != State::wanted || !first) return;
    first ? queue_.push_front(index) : queue_.push_back(index);
    changed_.notify_all();
}

void CourseGround::show(Page &page, ArtPicture data) {
    page.image = painter_.upload(described(data, false));
    page.image.enhanced = data.levels > 1U;
}

void CourseGround::next_frame() {
    ++frame_;
    uploads_ = 0;
    // Far pages leave memory; a race needs a few dozen at a time.
    constexpr std::size_t most = 96U;
    const std::lock_guard guard(lock_);
    auto shown = static_cast<std::size_t>(std::count_if(
        pages_.begin(), pages_.end(), [](const auto &p) { return p.state == State::shown; }));
    while (shown > most) {
        auto oldest = pages_.end();
        for (auto p = pages_.begin(); p != pages_.end(); ++p)
            if (p->state == State::shown && p->used + 240U < frame_ &&
                (oldest == pages_.end() || p->used < oldest->used))
                oldest = p;
        if (oldest == pages_.end()) break;
        Painter::release(oldest->image);
        oldest->state = State::absent;
        --shown;
    }
}

void CourseGround::draw() {
    const auto &view = painter_.view().shown;
    constexpr double soon = CourseArt::page_size;
    const auto touches = [&](const Rect &a, double reach) {
        return a.x < view.x + view.width + reach && a.x + a.width > view.x - reach &&
               a.y < view.y + view.height + reach && a.y + a.height > view.y - reach;
    };
    std::vector<std::size_t> visible;
    {
        std::unique_lock guard(lock_);
        for (std::size_t i = 0; i < pages_.size(); ++i) {
            if (touches(pages_[i].area, 0.0)) visible.push_back(i), want(i, true);
            else if (touches(pages_[i].area, soon)) {
                want(i, false);
                pages_[i].used = frame_;
                // One page early per frame keeps the next ones ready.
                if (pages_[i].state == State::ready && uploads_ == 0) {
                    ++uploads_;
                    pages_[i].state = State::shown;
                    show(pages_[i], std::exchange(pages_[i].data, {}));
                }
            }
        }
        for (const auto i : visible) {
            auto &page = pages_[i];
            page.used = frame_;
            if (page.state == State::shown) continue;
            if (page.state != State::ready) ++waits_;
            changed_.wait(guard, [&] { return page.state == State::ready; });
            page.state = State::shown;
            show(page, std::exchange(page.data, {}));
        }
    }
    for (const auto i : visible) {
        const auto &page = pages_[i];
        const double m = CourseArt::page_margin;
        const double w = page.area.width + 2 * m, h = page.area.height + 2 * m;
        painter_.rectangle(Paint::ground, &page.image,
                           {static_cast<double>(page.area.x), static_cast<double>(page.area.y),
                            static_cast<double>(page.area.width),
                            static_cast<double>(page.area.height)},
                           {1, 1, 1, 1}, Layer::open,
                           {m / w, m / h, page.area.width / w, page.area.height / h});
    }
}

} // namespace mcr::hd
