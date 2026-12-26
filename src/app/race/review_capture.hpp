#pragma once

#include "mcr/app/review_telemetry.hpp"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace mcr::app::race {

// Non-blocking background PPM writer for live review frames.
// Never blocks the render thread: if the bounded queue is full, periodic ring
// frames are dropped and high-priority snapshots replace any queued ring frame.
class ReviewFrameWriter {
  public:
    explicit ReviewFrameWriter(ReviewSession &session);
    ~ReviewFrameWriter();

    ReviewFrameWriter(const ReviewFrameWriter &) = delete;
    ReviewFrameWriter &operator=(const ReviewFrameWriter &) = delete;

    // Copies/moves RGBA8 top-down pixels to the background writer.
    // Returns true if queued, false if dropped due to backpressure or invalid dimensions.
    bool submit(int width, int height, std::vector<std::uint8_t> rgba,
                ReviewFrameRequest request);

  private:
    struct Job {
        int width{};
        int height{};
        std::vector<std::uint8_t> rgba;
        ReviewFrameRequest request;
    };

    void run();
    bool write_ppm(const Job &job, int &out_width, int &out_height, std::string &error) const;

    ReviewSession &session_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Job> queue_;
    bool stopping_{};
    std::thread worker_;
};

} // namespace mcr::app::race
