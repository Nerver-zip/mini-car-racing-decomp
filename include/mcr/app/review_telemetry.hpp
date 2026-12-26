#pragma once

#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::app {

// Strictly read-only, opt-in live review telemetry, anomaly detection,
// lossless input recording, and file-based IPC for reviewing tracks while
// driving. No SDL, OpenGL, or audio dependencies; safe in portable builds.

inline constexpr int kReviewSchemaVersion = 1;

// Exact Track Studio projection (tools/track_studio/catalogue.hpp: to_uv).
// u points right in the picture; v points away from the viewer.
[[nodiscard]] std::array<double, 2U> review_world_to_uv(double x, double y) noexcept;

// Bits 2..5 of face_flags hold the Experimental League surface code; bits 0
// (rough) and 1 (barrier) keep their original meaning.
[[nodiscard]] std::string_view review_surface_name(std::uint8_t face_flags) noexcept;

[[nodiscard]] std::string_view
review_contact_name(simulation::GroundContactState state) noexcept;

[[nodiscard]] std::int64_t review_now_epoch_ms() noexcept;
[[nodiscard]] std::int64_t review_now_monotonic_ms() noexcept;

struct ReviewConfig {
    std::filesystem::path dir;
    std::int64_t frame_interval_ms{1000};
    std::size_t ring_size{60U};
    std::uint64_t telemetry_stride{6U}; // 20 Hz at 120 Hz simulation

    // Reads MCR_REVIEW_DIR / MCR_REVIEW_FRAME_MS / MCR_REVIEW_RING_SIZE /
    // MCR_REVIEW_TELEMETRY_STRIDE when present.
    [[nodiscard]] static std::optional<ReviewConfig>
    from_env_or_path(const std::optional<std::filesystem::path> &explicit_dir);
};

struct ReviewTrackMeta {
    std::size_t course_resource{};
    bool experimental{};
    std::size_t track_index{};
    std::size_t track_number{};
    std::string track_id;
    std::string track_name;
    std::string series_name;
    std::filesystem::path course_file;
    std::string course_sha256;
    std::size_t laps{1U};
    std::size_t car_model{};
    std::int32_t car_variant{};
    std::string car_name;
    std::vector<simulation::RouteSeam> seams;
    bool enhanced_graphics{};
    int resolution_w{};
    int resolution_h{};
    std::size_t car_graphics{1U};
    bool realistic_car_shadow{};
    bool time_trial{true};
    std::uint64_t start_sim_tick{};
    std::uint64_t initial_state_digest{};
};

struct ReviewTickSample {
    std::int64_t ts_ms{};
    std::int64_t mono_ms{};
    std::uint64_t attempt_tick{};
    std::uint64_t sim_tick{};
    std::string phase{"racing"}; // countdown | racing | finished | paused

    double pos_x{};
    double pos_y{};
    double pos_z{};
    double u{};
    double v{};
    double vel_x{};
    double vel_y{};
    double vel_z{};
    double speed{};
    double speed_2d{};
    double signed_speed{};
    double yaw{};
    double pitch{};
    double roll{};
    double lat_accel{};
    double slip_ratio{};

    float input_steering{};
    float input_throttle{};
    std::uint32_t input_buttons{};
    float ctrl_steer{};
    float ctrl_throttle{};
    bool gamepad_active{};

    std::int32_t face_id{-1};
    std::uint8_t face_flags{};
    std::int32_t surface_index{};
    std::int32_t layer{};
    double ground_z{};
    double height_above_ground{};
    simulation::GroundContactState contact_state{simulation::GroundContactState::on_ground};
    float slope_magnitude{};
    float slope_azimuth{};
    std::uint8_t wall_drag_active{};
    bool barrier_collided{};
    float barrier_seconds{};

    std::int32_t booster_timer{};
    std::int32_t push_ticks{};
    bool spin_active{};
    bool glue_active{};
    bool car_active{true};
    std::int32_t health{};
    std::int32_t max_health{};
    std::int32_t respawn_timer{};

    std::int32_t countdown_stage{};
    std::int32_t lap{};
    std::int32_t laps_started{-1};
    std::int32_t total_laps{1};
    std::int32_t checkpoint_progress{};
    std::int32_t required_checkpoints{};
    std::int32_t last_segment{-1};
    std::int32_t route_remaining{};
    std::int32_t route_length{};
    double progress_pct{};
    std::int32_t lap_ticks{};
    std::int32_t total_ticks{};
    std::int32_t destroyed_count{};
    bool wrong_way{};
    bool illegal_shortcut{};
    bool false_start{};
    bool hidden_occluded{};
    std::uint8_t indicator_alpha{};
    std::uint32_t seam_crossings{};
    double frame_ms{};
};

struct ReviewEvent {
    std::uint64_t seq{};
    std::int64_t ts_ms{};
    std::uint64_t attempt_tick{};
    std::uint64_t sim_tick{};
    std::string type;
    std::string severity{"info"}; // info | warn | issue
    bool wants_frame{};
    double pos_x{};
    double pos_y{};
    double pos_z{};
    double u{};
    double v{};
    std::int32_t face_id{-1};
    std::string surface;
    std::int32_t layer{};
    std::string detail_json{"{}"};
};

// Lossless input transition keyed by attempt_tick (0-based from start of attempt).
// Steering and throttle preserve exact IEEE-754 float bits during JSONL round-trip.
struct ReviewInputTransition {
    std::uint64_t attempt_tick{};
    float steering{};
    float throttle{};
    std::uint32_t buttons{};

    [[nodiscard]] bool same_input(const ReviewInputTransition &other) const noexcept {
        return steering == other.steering && throttle == other.throttle &&
               buttons == other.buttons;
    }
};

[[nodiscard]] std::string serialize_review_input_transition(const ReviewInputTransition &tr);
[[nodiscard]] std::vector<ReviewInputTransition>
parse_review_inputs_jsonl(std::string_view text);
[[nodiscard]] std::vector<ReviewInputTransition>
load_review_inputs_file(const std::filesystem::path &path);

struct ReviewAttemptSummary {
    std::uint64_t total_attempt_ticks{};
    std::uint64_t racing_ticks{};
    bool finished{};
    std::int32_t finish_ticks{};
    std::uint32_t crashes{};
    std::uint32_t respawns{};
    std::uint32_t hard_wall_hits{};
    std::uint32_t landing_jerks{};
    double max_landing_lift_z{};
    std::uint32_t big_air_count{};
    std::uint64_t longest_air_ticks{};
    std::uint32_t prolonged_occlusion_count{};
    std::uint64_t total_occluded_ticks{};
    std::uint64_t longest_occluded_ticks{};
    std::uint32_t wrong_way_count{};
    std::uint32_t shortcut_warning_count{};
    std::uint32_t stall_count{};
    std::uint32_t seam_crossings{};
    double max_speed_2d{};
    double avg_speed_2d{};
    std::map<std::string, std::uint64_t> surface_ticks;
    std::vector<std::int32_t> lap_ticks_history;
};

[[nodiscard]] std::string review_summary_to_json(const ReviewAttemptSummary &summary);
[[nodiscard]] std::string review_event_to_json(const ReviewEvent &event);
[[nodiscard]] std::string review_sample_to_json(const ReviewTickSample &sample);

// Pure state-machine anomaly detector shared between live sessions and
// headless deterministic replays (mcr_review_replay).
class ReviewAnomalyDetector {
  public:
    void reset();
    [[nodiscard]] std::vector<ReviewEvent> observe(const ReviewTickSample &sample);
    [[nodiscard]] const ReviewAttemptSummary &summary() const noexcept { return summary_; }
    void mark_finished(std::int32_t finish_ticks) noexcept {
        summary_.finished = true;
        summary_.finish_ticks = finish_ticks;
    }

  private:
    ReviewEvent make_event(const ReviewTickSample &s, std::string_view type,
                           std::string_view severity, bool wants_frame,
                           std::string detail_json = "{}");

    ReviewAttemptSummary summary_{};
    bool initialized_{};
    std::uint64_t next_seq_{1U};

    // Speed history ring for 6-tick speed-drop calculation.
    std::array<double, 8U> speed_history_{};
    std::size_t speed_count_{};
    std::size_t speed_cursor_{};

    // Previous tick flags & counters.
    std::int32_t prev_countdown_stage_{};
    std::int32_t prev_laps_started_{-1};
    std::int32_t prev_lap_ticks_{};
    bool prev_car_active_{true};
    double prev_pos_z_{};
    simulation::GroundContactState prev_contact_{simulation::GroundContactState::on_ground};
    float prev_barrier_seconds_{};
    bool prev_wrong_way_{};
    bool prev_shortcut_{};
    std::string prev_surface_;
    std::uint32_t prev_seam_crossings_{};

    // Debounce / streak tracking.
    bool green_emitted_{};
    std::uint64_t air_streak_{};
    std::uint64_t occluded_streak_{};
    bool occlusion_emitted_{};
    std::uint64_t stall_streak_{};
    std::uint64_t last_wall_hit_tick_{};
    bool has_wall_hit_{};
    std::uint64_t last_stall_tick_{};
    bool has_stall_{};
    std::uint64_t last_surface_change_tick_{};
    bool has_surface_change_{};
    double speed_sum_{};
};

// Builds a sample from the immutable simulation state after a finished tick.
[[nodiscard]] ReviewTickSample make_review_tick_sample(
    const simulation::OriginalVehicleState &state,
    const simulation::OriginalVehicleInput &raw_input,
    const simulation::TimeTrialSession *trial, bool illegal_shortcut,
    bool hidden_occluded, std::uint8_t indicator_alpha, bool gamepad_active,
    std::uint64_t attempt_tick, std::string_view phase, double frame_ms = 0.0);

struct ReviewFrameRequest {
    std::string reason;      // periodic | event:<type> | bookmark | pause | finish | ipc_snapshot
    std::string kind;        // ring | snapshot
    std::filesystem::path output_path; // target .ppm path
    std::uint64_t attempt_index{};
    std::string attempt_dir; // relative to review root, or empty when in menu
    std::uint64_t attempt_tick{};
    std::uint64_t sim_tick{};
    std::int64_t ts_ms{};
    double u{};
    double v{};
    bool downscale_if_large{}; // true for periodic ring frames
    std::string ipc_id;        // non-empty when an IPC ack must be written after save
    std::string ipc_label;
};

struct ReviewIpcCommand {
    std::string id;
    std::string cmd; // ping | snapshot | bookmark
    std::string label;
    std::int64_t ts_ms{};
};

struct ReviewMenuState {
    std::string screen;
    bool experimental_open{};
    std::size_t track_index{};
    std::string track_id;
    std::string track_name;
    std::string series_name;
    std::size_t selected_model{};
    std::int32_t selected_variant{};
    bool enhanced_graphics{};
    int resolution_w{};
    int resolution_h{};
};

// File-backed live review session manager. Safe to call record_captured_frame
// and write_ipc_ack from the background frame writer thread.
class ReviewSession {
  public:
    explicit ReviewSession(ReviewConfig config);
    ~ReviewSession();

    ReviewSession(const ReviewSession &) = delete;
    ReviewSession &operator=(const ReviewSession &) = delete;

    [[nodiscard]] const ReviewConfig &config() const noexcept { return config_; }
    [[nodiscard]] const std::filesystem::path &root_dir() const noexcept { return config_.dir; }

    // Menu hooks.
    void update_menu_state(const ReviewMenuState &menu);

    // Attempt lifecycle hooks.
    void begin_attempt(const ReviewTrackMeta &meta);
    void observe_tick(const ReviewTickSample &sample);
    void on_pause(bool paused, std::uint64_t attempt_tick, std::uint64_t sim_tick);
    void on_bookmark(std::string_view label, bool wants_frame,
                     std::string_view ipc_id = {});
    void end_attempt(std::string_view outcome, std::uint64_t final_state_digest,
                     std::int32_t finish_ticks = 0);

    // Polls commands/req_*.json (throttled to ~100 ms wall time).
    // Handles `ping` immediately, and queues `snapshot` / `bookmark` requests.
    // Returns true if a menu snapshot should be captured right away.
    std::optional<ReviewFrameRequest> poll_command(bool in_menu);

    // Called from the render thread right before presenting a frame.
    // Returns a frame capture request if a periodic, event, bookmark, pause,
    // finish, or IPC snapshot frame is due.
    std::optional<ReviewFrameRequest> take_frame_request(std::int64_t now_ms,
                                                         bool allow_periodic,
                                                         bool force_pause = false,
                                                         bool force_finish = false);

    // Called by the background writer after a frame file is atomically saved.
    void record_captured_frame(const ReviewFrameRequest &request, int width, int height,
                               bool ok, std::string_view error = {});

    // Writes commands/ack_<id>.json atomically.
    void write_ipc_ack(std::string_view id, bool ok, std::string_view cmd,
                       std::string_view detail_json);

    [[nodiscard]] bool has_active_attempt() const noexcept;
    [[nodiscard]] std::uint64_t current_attempt_index() const noexcept;
    [[nodiscard]] std::size_t current_input_count() const noexcept;
    [[nodiscard]] ReviewAttemptSummary current_summary() const;

  private:
    void ensure_directories();
    void write_session_file_locked();
    void write_live_state_locked(bool force);
    void write_meta_file_locked(const std::string &outcome,
                                std::uint64_t final_state_digest);
    void queue_frame_locked(std::string reason, std::string kind,
                            bool downscale_if_large, std::string ipc_id = {},
                            std::string ipc_label = {});
    void append_event_locked(const ReviewEvent &ev);
    void flush_streams_locked();
    [[nodiscard]] std::string make_snapshot_filename_locked(std::string_view tag) const;
    [[nodiscard]] std::string make_ring_filename_locked() const;
    void prune_ring_locked();

    ReviewConfig config_;
    mutable std::mutex mutex_;

    std::string session_id_;
    std::int64_t started_ts_ms_{};
    std::string phase_{"menu"};
    ReviewMenuState menu_{};

    bool attempt_active_{};
    std::uint64_t attempt_index_{};
    std::string attempt_rel_dir_;
    std::filesystem::path attempt_abs_dir_;
    ReviewTrackMeta track_{};
    std::int64_t attempt_start_ts_ms_{};
    std::int64_t attempt_end_ts_ms_{};
    std::uint64_t last_state_digest_{};
    bool has_last_sample_{};
    ReviewTickSample last_sample_{};
    ReviewAnomalyDetector detector_;
    std::vector<ReviewEvent> recent_events_;

    std::optional<ReviewInputTransition> last_input_;
    std::size_t input_count_{};
    bool paused_{};

    std::ofstream telemetry_out_;
    std::ofstream events_out_;
    std::ofstream inputs_out_;
    std::ofstream frames_out_;

    std::int64_t last_live_write_ms_{};
    std::int64_t last_ipc_poll_ms_{};
    std::int64_t last_periodic_frame_ms_{};
    std::int64_t last_event_frame_ms_{};
    std::uint64_t ring_seq_{};
    std::uint64_t snapshot_seq_{};
    std::vector<std::filesystem::path> ring_files_;
    std::vector<ReviewFrameRequest> pending_frames_;
    std::string last_frame_rel_path_;
};

// Convenience helper to compute SHA-256 hex of a file (empty string on failure).
[[nodiscard]] std::string review_file_sha256_hex(const std::filesystem::path &path);

} // namespace mcr::app
