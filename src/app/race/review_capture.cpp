#include "review_capture.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>

namespace mcr::app::race {

ReviewFrameWriter::ReviewFrameWriter(ReviewSession &session)
    : session_(session), worker_([this] { run(); }) {}

ReviewFrameWriter::~ReviewFrameWriter() {
    {
        std::scoped_lock lock(mutex_);
        stopping_ = true;
    }
    cv_.notify_one();
    if (worker_.joinable()) worker_.join();
}

bool ReviewFrameWriter::submit(int width, int height, std::vector<std::uint8_t> rgba,
                               ReviewFrameRequest request) {
    if (width <= 0 || height <= 0) {
        session_.record_captured_frame(request, 0, 0, false, "invalid frame dimensions");
        return false;
    }
    const std::size_t expected =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U;
    if (rgba.size() != expected) {
        session_.record_captured_frame(request, 0, 0, false, "unexpected pixel buffer size");
        return false;
    }
    {
        std::scoped_lock lock(mutex_);
        if (stopping_) return false;
        const bool is_ring = request.kind == "ring";
        if (queue_.size() >= 2U) {
            if (is_ring) {
                return false; // Drop periodic frame rather than stalling the game.
            }
            bool replaced = false;
            for (auto it = queue_.begin(); it != queue_.end(); ++it) {
                if (it->request.kind == "ring") {
                    queue_.erase(it);
                    replaced = true;
                    break;
                }
            }
            if (!replaced) {
                queue_.pop_front();
            }
        }
        queue_.push_back(Job{width, height, std::move(rgba), std::move(request)});
    }
    cv_.notify_one();
    return true;
}

void ReviewFrameWriter::run() {
    for (;;) {
        Job job;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (queue_.empty()) {
                if (stopping_) return;
                continue;
            }
            job = std::move(queue_.front());
            queue_.pop_front();
        }
        int out_w = 0;
        int out_h = 0;
        std::string error;
        const bool ok = write_ppm(job, out_w, out_h, error);
        session_.record_captured_frame(job.request, out_w, out_h, ok, error);
    }
}

bool ReviewFrameWriter::write_ppm(const Job &job, int &out_width, int &out_height,
                                  std::string &error) const {
    const int src_w = job.width;
    const int src_h = job.height;
    const int step = (job.request.downscale_if_large && src_w > 960) ? 2 : 1;
    out_width = std::max(1, src_w / step);
    out_height = std::max(1, src_h / step);

    const std::string header =
        "P6\n" + std::to_string(out_width) + ' ' + std::to_string(out_height) + "\n255\n";
    const std::size_t pixel_bytes =
        static_cast<std::size_t>(out_width) * static_cast<std::size_t>(out_height) * 3U;
    std::vector<char> buffer;
    buffer.resize(header.size() + pixel_bytes);
    std::copy(header.begin(), header.end(), buffer.begin());

    char *dst = buffer.data() + header.size();
    const std::uint8_t *src = job.rgba.data();
    if (step == 1) {
        const std::size_t pixels =
            static_cast<std::size_t>(out_width) * static_cast<std::size_t>(out_height);
        for (std::size_t i = 0U; i < pixels; ++i) {
            dst[i * 3U] = static_cast<char>(src[i * 4U]);
            dst[i * 3U + 1U] = static_cast<char>(src[i * 4U + 1U]);
            dst[i * 3U + 2U] = static_cast<char>(src[i * 4U + 2U]);
        }
    } else {
        for (int y = 0; y < out_height; ++y) {
            const int sy = y * 2;
            const std::size_t row0 = static_cast<std::size_t>(sy) * static_cast<std::size_t>(src_w);
            const std::size_t row1 =
                static_cast<std::size_t>(std::min(sy + 1, src_h - 1)) * static_cast<std::size_t>(src_w);
            for (int x = 0; x < out_width; ++x) {
                const int sx0 = x * 2;
                const int sx1 = std::min(sx0 + 1, src_w - 1);
                const std::size_t p00 = (row0 + static_cast<std::size_t>(sx0)) * 4U;
                const std::size_t p01 = (row0 + static_cast<std::size_t>(sx1)) * 4U;
                const std::size_t p10 = (row1 + static_cast<std::size_t>(sx0)) * 4U;
                const std::size_t p11 = (row1 + static_cast<std::size_t>(sx1)) * 4U;
                const std::size_t out_idx =
                    (static_cast<std::size_t>(y) * static_cast<std::size_t>(out_width) +
                     static_cast<std::size_t>(x)) *
                    3U;
                for (std::size_t c = 0U; c < 3U; ++c) {
                    const unsigned sum = static_cast<unsigned>(src[p00 + c]) +
                                         static_cast<unsigned>(src[p01 + c]) +
                                         static_cast<unsigned>(src[p10 + c]) +
                                         static_cast<unsigned>(src[p11 + c]);
                    dst[out_idx + c] = static_cast<char>(sum >> 2U);
                }
            }
        }
    }

    const auto &target = job.request.output_path;
    std::error_code ec;
    if (!target.parent_path().empty()) {
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec) {
            error = ec.message();
            return false;
        }
    }
    auto tmp = target;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "could not open temporary frame file";
            return false;
        }
        out.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        out.flush();
        if (!out) {
            error = "failed writing frame bytes";
            return false;
        }
    }
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        error = ec.message();
        return false;
    }
    return true;
}

} // namespace mcr::app::race
