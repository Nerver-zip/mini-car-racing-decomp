#include "mcr/app/review_telemetry.hpp"

#include "mcr/core/sha256.hpp"
#include "mcr/platform/files.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <system_error>

namespace mcr::app {
namespace {

using Json = nlohmann::ordered_json;

bool atomic_write_text(const std::filesystem::path &path, std::string_view content) {
    std::error_code ec;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) return false;
    }
    auto tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out) return false;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

std::string format_index(std::uint64_t value, int width = 4) {
    std::ostringstream oss;
    oss << std::setw(width) << std::setfill('0') << value;
    return oss.str();
}

std::string sanitize_tag(std::string_view input, std::size_t max_len = 32U) {
    std::string out;
    out.reserve(std::min(input.size(), max_len));
    for (char c : input) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
            out.push_back(c);
        } else if (c >= 'A' && c <= 'Z') {
            out.push_back(static_cast<char>(c - 'A' + 'a'));
        } else if (c == ':' || c == ' ') {
            out.push_back('_');
        }
        if (out.size() >= max_len) break;
    }
    return out.empty() ? "item" : out;
}

std::int64_t parse_env_i64(const char *name, std::int64_t fallback, std::int64_t min_val,
                           std::int64_t max_val) {
    const char *raw = std::getenv(name);
    if (!raw || !*raw) return fallback;
    char *end = nullptr;
    const long long val = std::strtoll(raw, &end, 10);
    if (!end || *end != '\0') return fallback;
    return std::clamp<std::int64_t>(static_cast<std::int64_t>(val), min_val, max_val);
}

Json seams_to_json(const std::vector<simulation::RouteSeam> &seams) {
    Json arr = Json::array();
    for (const auto &s : seams) {
        arr.push_back({s.x0, s.y0, s.x1, s.y1, s.z, s.move[0], s.move[1], s.move[2]});
    }
    return arr;
}

Json summary_to_json_obj(const ReviewAttemptSummary &s) {
    Json surface = Json::object();
    for (const auto &[k, v] : s.surface_ticks) surface[k] = v;
    return {
        {"total_attempt_ticks", s.total_attempt_ticks},
        {"racing_ticks", s.racing_ticks},
        {"finished", s.finished},
        {"finish_ticks", s.finish_ticks},
        {"crashes", s.crashes},
        {"respawns", s.respawns},
        {"hard_wall_hits", s.hard_wall_hits},
        {"landing_jerks", s.landing_jerks},
        {"max_landing_lift_z", s.max_landing_lift_z},
        {"big_air_count", s.big_air_count},
        {"longest_air_ticks", s.longest_air_ticks},
        {"prolonged_occlusion_count", s.prolonged_occlusion_count},
        {"total_occluded_ticks", s.total_occluded_ticks},
        {"longest_occluded_ticks", s.longest_occluded_ticks},
        {"wrong_way_count", s.wrong_way_count},
        {"shortcut_warning_count", s.shortcut_warning_count},
        {"stall_count", s.stall_count},
        {"seam_crossings", s.seam_crossings},
        {"max_speed_2d", s.max_speed_2d},
        {"avg_speed_2d", s.avg_speed_2d},
        {"surface_ticks", surface},
        {"lap_ticks_history", s.lap_ticks_history},
    };
}

Json event_to_json_obj(const ReviewEvent &ev) {
    Json detail = Json::object();
    if (!ev.detail_json.empty()) {
        const auto parsed = Json::parse(ev.detail_json, nullptr, false);
        if (!parsed.is_discarded()) detail = parsed;
    }
    return {
        {"seq", ev.seq},
        {"ts_ms", ev.ts_ms},
        {"attempt_tick", ev.attempt_tick},
        {"sim_tick", ev.sim_tick},
        {"type", ev.type},
        {"severity", ev.severity},
        {"wants_frame", ev.wants_frame},
        {"pos", {ev.pos_x, ev.pos_y, ev.pos_z}},
        {"u", ev.u},
        {"v", ev.v},
        {"face_id", ev.face_id},
        {"surface", ev.surface},
        {"layer", ev.layer},
        {"detail", detail},
    };
}

Json sample_to_json_obj(const ReviewTickSample &s) {
    return {
        {"ts_ms", s.ts_ms},
        {"mono_ms", s.mono_ms},
        {"attempt_tick", s.attempt_tick},
        {"sim_tick", s.sim_tick},
        {"phase", s.phase},
        {"pos", {s.pos_x, s.pos_y, s.pos_z}},
        {"u", s.u},
        {"v", s.v},
        {"vel", {s.vel_x, s.vel_y, s.vel_z}},
        {"speed", s.speed},
        {"speed_2d", s.speed_2d},
        {"signed_speed", s.signed_speed},
        {"yaw", s.yaw},
        {"pitch", s.pitch},
        {"roll", s.roll},
        {"lat_accel", s.lat_accel},
        {"slip_ratio", s.slip_ratio},
        {"input_steering", s.input_steering},
        {"input_throttle", s.input_throttle},
        {"input_buttons", s.input_buttons},
        {"ctrl_steer", s.ctrl_steer},
        {"ctrl_throttle", s.ctrl_throttle},
        {"gamepad_active", s.gamepad_active},
        {"face_id", s.face_id},
        {"face_flags", s.face_flags},
        {"surface", std::string(review_surface_name(s.face_flags))},
        {"surface_index", s.surface_index},
        {"layer", s.layer},
        {"ground_z", s.ground_z},
        {"height_above_ground", s.height_above_ground},
        {"contact_state", std::string(review_contact_name(s.contact_state))},
        {"slope_magnitude", s.slope_magnitude},
        {"slope_azimuth", s.slope_azimuth},
        {"wall_drag_active", s.wall_drag_active},
        {"barrier_collided", s.barrier_collided},
        {"barrier_seconds", s.barrier_seconds},
        {"booster_timer", s.booster_timer},
        {"push_ticks", s.push_ticks},
        {"spin_active", s.spin_active},
        {"glue_active", s.glue_active},
        {"car_active", s.car_active},
        {"health", s.health},
        {"max_health", s.max_health},
        {"respawn_timer", s.respawn_timer},
        {"countdown_stage", s.countdown_stage},
        {"lap", s.lap},
        {"laps_started", s.laps_started},
        {"total_laps", s.total_laps},
        {"checkpoint_progress", s.checkpoint_progress},
        {"required_checkpoints", s.required_checkpoints},
        {"last_segment", s.last_segment},
        {"route_remaining", s.route_remaining},
        {"route_length", s.route_length},
        {"progress_pct", s.progress_pct},
        {"lap_ticks", s.lap_ticks},
        {"total_ticks", s.total_ticks},
        {"destroyed_count", s.destroyed_count},
        {"wrong_way", s.wrong_way},
        {"illegal_shortcut", s.illegal_shortcut},
        {"false_start", s.false_start},
        {"hidden_occluded", s.hidden_occluded},
        {"indicator_alpha", s.indicator_alpha},
        {"seam_crossings", s.seam_crossings},
        {"frame_ms", s.frame_ms},
    };
}

} // namespace

std::array<double, 2U> review_world_to_uv(double x, double y) noexcept {
    constexpr double k = 0.70710678118654752440; // sqrt(0.5)
    return {(x + y) * k, (y - x) * k};
}

std::string_view review_surface_name(std::uint8_t face_flags) noexcept {
    const unsigned surface_code = (static_cast<unsigned>(face_flags) >> 2U) & 0x0FU;
    if (surface_code == 1U) return "ice";
    if (surface_code == 2U) return "mud";
    if (surface_code == 3U) return "grip";
    if ((face_flags & 0x02U) != 0U) return "barrier";
    if ((face_flags & 0x01U) != 0U) return "rough";
    return "road";
}

std::string_view review_contact_name(simulation::GroundContactState state) noexcept {
    switch (state) {
    case simulation::GroundContactState::airborne: return "airborne";
    case simulation::GroundContactState::landing: return "landing";
    case simulation::GroundContactState::on_ground: return "on_ground";
    }
    return "unknown";
}

std::int64_t review_now_epoch_ms() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::int64_t review_now_monotonic_ms() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::optional<ReviewConfig>
ReviewConfig::from_env_or_path(const std::optional<std::filesystem::path> &explicit_dir) {
    std::filesystem::path dir;
    if (explicit_dir && !explicit_dir->empty()) {
        dir = *explicit_dir;
    } else if (const char *env = std::getenv("MCR_REVIEW_DIR"); env && *env) {
        dir = env;
    } else {
        return std::nullopt;
    }
    ReviewConfig cfg;
    cfg.dir = std::move(dir);
    cfg.frame_interval_ms = parse_env_i64("MCR_REVIEW_FRAME_MS", 1000, 100, 60000);
    cfg.ring_size = static_cast<std::size_t>(parse_env_i64("MCR_REVIEW_RING_SIZE", 60, 5, 600));
    cfg.telemetry_stride =
        static_cast<std::uint64_t>(parse_env_i64("MCR_REVIEW_TELEMETRY_STRIDE", 6, 1, 120));
    return cfg;
}

std::string review_file_sha256_hex(const std::filesystem::path &path) {
    if (path.empty()) return {};
    const auto bytes = platform::read_file(path, 64U * 1024U * 1024U);
    if (!bytes) return {};
    return sha256_hex(*bytes);
}

std::string serialize_review_input_transition(const ReviewInputTransition &tr) {
    Json obj{
        {"t", tr.attempt_tick},
        {"s", static_cast<double>(tr.steering)},
        {"h", static_cast<double>(tr.throttle)},
        {"b", tr.buttons},
        {"sb", std::bit_cast<std::uint32_t>(tr.steering)},
        {"hb", std::bit_cast<std::uint32_t>(tr.throttle)},
    };
    return obj.dump();
}

std::vector<ReviewInputTransition> parse_review_inputs_jsonl(std::string_view text) {
    std::vector<ReviewInputTransition> out;
    std::size_t pos = 0U;
    while (pos < text.size()) {
        const std::size_t end = text.find('\n', pos);
        const std::string_view line =
            text.substr(pos, end == std::string_view::npos ? text.size() - pos : end - pos);
        pos = end == std::string_view::npos ? text.size() : end + 1U;
        if (line.empty() || line == "\r") continue;
        const auto obj = Json::parse(line, nullptr, false);
        if (obj.is_discarded() || !obj.is_object()) continue;
        ReviewInputTransition tr;
        tr.attempt_tick = obj.value("t", std::uint64_t{0});
        if (obj.contains("sb"))
            tr.steering = std::bit_cast<float>(obj.at("sb").get<std::uint32_t>());
        else if (obj.contains("s"))
            tr.steering = obj.at("s").get<float>();
        else if (obj.contains("steering"))
            tr.steering = obj.at("steering").get<float>();
        if (obj.contains("hb"))
            tr.throttle = std::bit_cast<float>(obj.at("hb").get<std::uint32_t>());
        else if (obj.contains("h"))
            tr.throttle = obj.at("h").get<float>();
        else if (obj.contains("throttle"))
            tr.throttle = obj.at("throttle").get<float>();
        tr.buttons = obj.value("b", obj.value("buttons", std::uint32_t{0}));
        out.push_back(tr);
    }
    return out;
}

std::vector<ReviewInputTransition> load_review_inputs_file(const std::filesystem::path &path) {
    const auto text = platform::read_text(path, 64U * 1024U * 1024U);
    if (!text) throw std::runtime_error("could not read review inputs: " + platform::utf8(path));
    return parse_review_inputs_jsonl(*text);
}

std::string review_summary_to_json(const ReviewAttemptSummary &summary) {
    return summary_to_json_obj(summary).dump();
}

std::string review_event_to_json(const ReviewEvent &event) {
    return event_to_json_obj(event).dump();
}

std::string review_sample_to_json(const ReviewTickSample &sample) {
    return sample_to_json_obj(sample).dump();
}

// ---- ReviewAnomalyDetector --------------------------------------------------

void ReviewAnomalyDetector::reset() {
    summary_ = {};
    initialized_ = false;
    next_seq_ = 1U;
    speed_history_ = {};
    speed_count_ = 0U;
    speed_cursor_ = 0U;
    prev_countdown_stage_ = 0;
    prev_laps_started_ = -1;
    prev_lap_ticks_ = 0;
    prev_car_active_ = true;
    prev_pos_z_ = 0.0;
    prev_contact_ = simulation::GroundContactState::on_ground;
    prev_barrier_seconds_ = 0.0F;
    prev_wrong_way_ = false;
    prev_shortcut_ = false;
    prev_surface_.clear();
    prev_seam_crossings_ = 0U;
    green_emitted_ = false;
    air_streak_ = 0U;
    occluded_streak_ = 0U;
    occlusion_emitted_ = false;
    stall_streak_ = 0U;
    last_wall_hit_tick_ = 0U;
    has_wall_hit_ = false;
    last_stall_tick_ = 0U;
    has_stall_ = false;
    last_surface_change_tick_ = 0U;
    has_surface_change_ = false;
    speed_sum_ = 0.0;
}

ReviewEvent ReviewAnomalyDetector::make_event(const ReviewTickSample &s, std::string_view type,
                                              std::string_view severity, bool wants_frame,
                                              std::string detail_json) {
    return ReviewEvent{
        .seq = next_seq_++,
        .ts_ms = s.ts_ms,
        .attempt_tick = s.attempt_tick,
        .sim_tick = s.sim_tick,
        .type = std::string(type),
        .severity = std::string(severity),
        .wants_frame = wants_frame,
        .pos_x = s.pos_x,
        .pos_y = s.pos_y,
        .pos_z = s.pos_z,
        .u = s.u,
        .v = s.v,
        .face_id = s.face_id,
        .surface = std::string(review_surface_name(s.face_flags)),
        .layer = s.layer,
        .detail_json = std::move(detail_json),
    };
}

std::vector<ReviewEvent> ReviewAnomalyDetector::observe(const ReviewTickSample &s) {
    std::vector<ReviewEvent> events;
    const std::string surface(review_surface_name(s.face_flags));

    ++summary_.total_attempt_ticks;
    if (s.speed_2d > summary_.max_speed_2d) summary_.max_speed_2d = s.speed_2d;

    const bool racing = s.countdown_stage >= simulation::kCountdownGreenStage || s.countdown_stage < 0;
    if (racing && s.phase == "racing") {
        ++summary_.racing_ticks;
        speed_sum_ += s.speed_2d;
        summary_.avg_speed_2d = speed_sum_ / static_cast<double>(summary_.racing_ticks);
        ++summary_.surface_ticks[surface];
    }

    // Track speed drop over last 6 ticks.
    const double older_speed =
        speed_count_ >= 6U ? speed_history_[(speed_cursor_ + speed_history_.size() - 6U) %
                                            speed_history_.size()]
                           : s.speed_2d;
    speed_history_[speed_cursor_] = s.speed_2d;
    speed_cursor_ = (speed_cursor_ + 1U) % speed_history_.size();
    speed_count_ = std::min(speed_count_ + 1U, speed_history_.size());

    if (!initialized_) {
        initialized_ = true;
        prev_countdown_stage_ = s.countdown_stage;
        prev_laps_started_ = s.laps_started;
        prev_lap_ticks_ = s.lap_ticks;
        prev_car_active_ = s.car_active;
        prev_pos_z_ = s.pos_z;
        prev_contact_ = s.contact_state;
        prev_barrier_seconds_ = s.barrier_seconds;
        prev_wrong_way_ = s.wrong_way;
        prev_shortcut_ = s.illegal_shortcut;
        prev_surface_ = surface;
        prev_seam_crossings_ = s.seam_crossings;
        return events;
    }

    // Countdown green.
    if (!green_emitted_ && s.countdown_stage >= simulation::kCountdownGreenStage &&
        prev_countdown_stage_ < simulation::kCountdownGreenStage) {
        green_emitted_ = true;
        events.push_back(make_event(s, "countdown_green", "info", false));
    }

    // Lap completion.
    if (s.laps_started > prev_laps_started_ && prev_laps_started_ >= 0) {
        const std::int32_t lap_time = prev_lap_ticks_;
        summary_.lap_ticks_history.push_back(lap_time);
        events.push_back(make_event(
            s, "lap_complete", "info", false,
            Json{{"lap_number", prev_laps_started_ + 1}, {"lap_ticks", lap_time}}.dump()));
    }

    // Crash / destruction & respawn.
    if (prev_car_active_ && !s.car_active) {
        ++summary_.crashes;
        events.push_back(make_event(
            s, "crash_destroyed", "issue", true,
            Json{{"false_start", s.false_start}, {"destroyed_count", s.destroyed_count}}.dump()));
    } else if (!prev_car_active_ && s.car_active) {
        ++summary_.respawns;
        events.push_back(make_event(s, "respawn", "info", false));
    }

    // Airborne streak and landing jerk detection.
    if (s.car_active && s.contact_state == simulation::GroundContactState::airborne) {
        ++air_streak_;
        if (air_streak_ > summary_.longest_air_ticks) summary_.longest_air_ticks = air_streak_;
    } else {
        if (prev_contact_ == simulation::GroundContactState::airborne && s.car_active) {
            if (air_streak_ >= 36U) {
                ++summary_.big_air_count;
                events.push_back(make_event(
                    s, "big_air", "warn", true,
                    Json{{"air_ticks", air_streak_},
                         {"air_seconds", static_cast<double>(air_streak_) / 120.0}}
                        .dump()));
            }
            const double lift = std::max(s.ground_z - prev_pos_z_, s.pos_z - prev_pos_z_);
            if (lift > 0.08) {
                ++summary_.landing_jerks;
                if (lift > summary_.max_landing_lift_z) summary_.max_landing_lift_z = lift;
                events.push_back(make_event(
                    s, "landing_jerk", "issue", true,
                    Json{{"lift_z", lift},
                         {"prev_pos_z", prev_pos_z_},
                         {"ground_z", s.ground_z},
                         {"pos_z", s.pos_z},
                         {"air_ticks", air_streak_}}
                        .dump()));
            }
        }
        air_streak_ = 0U;
    }

    // Hard wall hit / prolonged barrier grind.
    const double speed_drop = older_speed - s.speed_2d;
    const bool wall_impact =
        s.barrier_collided && speed_drop >= 0.50 && s.car_active && racing;
    const bool wall_grind =
        s.barrier_seconds >= 0.35F && prev_barrier_seconds_ < 0.35F && s.car_active && racing;
    if ((wall_impact || wall_grind) &&
        (!has_wall_hit_ || s.attempt_tick - last_wall_hit_tick_ >= 72U)) {
        has_wall_hit_ = true;
        last_wall_hit_tick_ = s.attempt_tick;
        ++summary_.hard_wall_hits;
        events.push_back(make_event(
            s, "hard_wall_hit", "issue", true,
            Json{{"speed_drop", speed_drop},
                 {"barrier_seconds", s.barrier_seconds},
                 {"kind", wall_impact ? "impact" : "grind"}}
                .dump()));
    }

    // Wrong way.
    if (!prev_wrong_way_ && s.wrong_way) {
        ++summary_.wrong_way_count;
        events.push_back(make_event(s, "wrong_way_start", "warn", true));
    } else if (prev_wrong_way_ && !s.wrong_way) {
        events.push_back(make_event(s, "wrong_way_end", "info", false));
    }

    // Illegal shortcut warning.
    if (!prev_shortcut_ && s.illegal_shortcut) {
        ++summary_.shortcut_warning_count;
        events.push_back(make_event(s, "illegal_shortcut_start", "warn", true));
    } else if (prev_shortcut_ && !s.illegal_shortcut) {
        events.push_back(make_event(s, "illegal_shortcut_end", "info", false));
    }

    // Prolonged occlusion.
    if (s.car_active && s.hidden_occluded && racing) {
        ++occluded_streak_;
        ++summary_.total_occluded_ticks;
        if (occluded_streak_ > summary_.longest_occluded_ticks)
            summary_.longest_occluded_ticks = occluded_streak_;
        if (occluded_streak_ == 48U && !occlusion_emitted_) {
            occlusion_emitted_ = true;
            ++summary_.prolonged_occlusion_count;
            events.push_back(make_event(
                s, "prolonged_occlusion", "issue", true,
                Json{{"occluded_ticks", occluded_streak_}, {"phase", "enter"}}.dump()));
        }
    } else {
        if (occluded_streak_ >= 36U && !occlusion_emitted_) {
            ++summary_.prolonged_occlusion_count;
            events.push_back(make_event(
                s, "prolonged_occlusion", "warn", true,
                Json{{"occluded_ticks", occluded_streak_},
                     {"occluded_seconds", static_cast<double>(occluded_streak_) / 120.0},
                     {"phase", "exit"}}
                    .dump()));
        } else if (occlusion_emitted_) {
            events.push_back(make_event(
                s, "prolonged_occlusion", "info", false,
                Json{{"occluded_ticks", occluded_streak_},
                     {"occluded_seconds", static_cast<double>(occluded_streak_) / 120.0},
                     {"phase", "exit"}}
                    .dump()));
        }
        occluded_streak_ = 0U;
        occlusion_emitted_ = false;
    }

    // Stall or stuck detection.
    if (racing && s.phase == "racing" && s.car_active && s.input_throttle > 0.5F &&
        s.speed_2d < 0.25) {
        ++stall_streak_;
        if (stall_streak_ >= 180U &&
            (!has_stall_ || s.attempt_tick - last_stall_tick_ >= 360U)) {
            has_stall_ = true;
            last_stall_tick_ = s.attempt_tick;
            ++summary_.stall_count;
            events.push_back(make_event(
                s, "stall_or_stuck", "issue", true,
                Json{{"stall_ticks", stall_streak_}, {"speed_2d", s.speed_2d}}.dump()));
        }
    } else {
        stall_streak_ = 0U;
    }

    // Notable surface transitions.
    if (surface != prev_surface_ && s.car_active &&
        (!has_surface_change_ || s.attempt_tick - last_surface_change_tick_ >= 30U)) {
        const auto special = [](std::string_view n) {
            return n == "ice" || n == "mud" || n == "grip" || n == "rough";
        };
        if (special(surface) || special(prev_surface_)) {
            has_surface_change_ = true;
            last_surface_change_tick_ = s.attempt_tick;
            events.push_back(make_event(
                s, "surface_change", "info", false,
                Json{{"from", prev_surface_}, {"to", surface}}.dump()));
        }
    }

    // Seam crossings (e.g. Penrose).
    if (s.seam_crossings > prev_seam_crossings_) {
        summary_.seam_crossings = s.seam_crossings;
        events.push_back(make_event(
            s, "seam_crossed", "info", true,
            Json{{"count", s.seam_crossings}}.dump()));
    }

    prev_countdown_stage_ = s.countdown_stage;
    prev_laps_started_ = s.laps_started;
    prev_lap_ticks_ = s.lap_ticks;
    prev_car_active_ = s.car_active;
    prev_pos_z_ = s.pos_z;
    prev_contact_ = s.contact_state;
    prev_barrier_seconds_ = s.barrier_seconds;
    prev_wrong_way_ = s.wrong_way;
    prev_shortcut_ = s.illegal_shortcut;
    prev_surface_ = surface;
    prev_seam_crossings_ = s.seam_crossings;
    return events;
}

ReviewTickSample make_review_tick_sample(const simulation::OriginalVehicleState &state,
                                         const simulation::OriginalVehicleInput &raw_input,
                                         const simulation::TimeTrialSession *trial,
                                         bool illegal_shortcut, bool hidden_occluded,
                                         std::uint8_t indicator_alpha, bool gamepad_active,
                                         std::uint64_t attempt_tick, std::string_view phase,
                                         double frame_ms) {
    ReviewTickSample s;
    s.ts_ms = review_now_epoch_ms();
    s.mono_ms = review_now_monotonic_ms();
    s.attempt_tick = attempt_tick;
    s.sim_tick = state.tick;
    s.phase = std::string(phase);

    s.pos_x = state.pos_x;
    s.pos_y = state.pos_y;
    s.pos_z = state.pos_z;
    const auto uv = review_world_to_uv(state.pos_x, state.pos_y);
    s.u = uv[0];
    s.v = uv[1];
    s.vel_x = state.vel_x;
    s.vel_y = state.vel_y;
    s.vel_z = state.vel_z;
    s.speed = state.speed;
    s.speed_2d = static_cast<double>(state.speed_2d);
    s.signed_speed = static_cast<double>(state.signed_speed);
    s.yaw = state.yaw;
    s.pitch = state.pitch;
    s.roll = state.roll;
    s.lat_accel = static_cast<double>(state.lat_accel);
    s.slip_ratio = static_cast<double>(state.slip_ratio);

    s.input_steering = raw_input.steering;
    s.input_throttle = raw_input.throttle;
    s.input_buttons = raw_input.buttons;
    s.ctrl_steer = state.ctrl_steer;
    s.ctrl_throttle = state.ctrl_throttle;
    s.gamepad_active = gamepad_active;

    s.face_id = state.face_id;
    s.face_flags = state.face_flags;
    s.surface_index = state.surface_index;
    s.layer = state.current_layer;
    s.ground_z = state.ground_z;
    s.height_above_ground = state.pos_z - state.ground_z;
    s.contact_state = state.contact_state;
    s.slope_magnitude = state.slope_magnitude;
    s.slope_azimuth = state.slope_azimuth;
    s.wall_drag_active = state.wall_drag_active;
    s.barrier_collided = state.barrier_collided_this_tick;
    s.barrier_seconds = state.barrier_seconds;

    s.booster_timer = state.booster_timer;
    s.push_ticks = state.push_ticks;
    s.spin_active = state.spin_active;
    s.glue_active = state.glue_active;
    s.car_active = state.car_active;
    s.health = state.current_health;
    s.max_health = state.max_health;
    s.respawn_timer = state.respawn_timer;

    if (trial) {
        const auto &d = trial->driver();
        s.countdown_stage = trial->countdown_stage();
        s.laps_started = d.laps_started;
        s.total_laps = trial->config().laps;
        s.lap = std::clamp(d.laps_started + 1, 0, std::max(0, s.total_laps));
        s.checkpoint_progress = d.checkpoint_progress;
        s.required_checkpoints = trial->config().required_checkpoints;
        s.last_segment = d.last_segment;
        s.route_remaining = d.route_remaining;
        s.route_length = trial->config().route_length;
        if (s.route_length > 0 && d.route_remaining >= 0) {
            const double lap_frac =
                std::clamp(1.0 - static_cast<double>(d.route_remaining) /
                                     static_cast<double>(s.route_length),
                           0.0, 1.0);
            const double base_lap = std::max(0, d.laps_started);
            s.progress_pct = std::clamp(
                (base_lap + lap_frac) / static_cast<double>(std::max(1, s.total_laps)) * 100.0,
                0.0, 100.0);
        }
        s.lap_ticks = d.lap_ticks;
        s.total_ticks = d.total_ticks;
        s.destroyed_count = d.destroyed_count;
        s.wrong_way = d.wrong_way();
        s.false_start = d.false_start;
        s.seam_crossings = trial->seam_crossings();
        if (trial->finished())
            s.phase = "finished";
        else if (s.countdown_stage >= 0 && s.countdown_stage < simulation::kCountdownGreenStage)
            s.phase = "countdown";
    }
    s.illegal_shortcut = illegal_shortcut;
    s.hidden_occluded = hidden_occluded;
    s.indicator_alpha = indicator_alpha;
    s.frame_ms = frame_ms;
    return s;
}

// ---- ReviewSession ----------------------------------------------------------

ReviewSession::ReviewSession(ReviewConfig config)
    : config_(std::move(config)), started_ts_ms_(review_now_epoch_ms()) {
    session_id_ = "session_" + std::to_string(started_ts_ms_);
    ensure_directories();
    std::scoped_lock lock(mutex_);
    write_session_file_locked();
    write_live_state_locked(true);
}

ReviewSession::~ReviewSession() {
    std::scoped_lock lock(mutex_);
    if (attempt_active_) {
        write_meta_file_locked("session_closed", last_state_digest_);
        flush_streams_locked();
        attempt_active_ = false;
    }
    phase_ = "closed";
    write_live_state_locked(true);
}

void ReviewSession::ensure_directories() {
    std::error_code ec;
    std::filesystem::create_directories(config_.dir / "attempts", ec);
    std::filesystem::create_directories(config_.dir / "ring", ec);
    std::filesystem::create_directories(config_.dir / "snapshots", ec);
    std::filesystem::create_directories(config_.dir / "commands", ec);
}

void ReviewSession::write_session_file_locked() {
    Json obj{
        {"schema", kReviewSchemaVersion},
        {"session_id", session_id_},
        {"started_ts_ms", started_ts_ms_},
        {"frame_interval_ms", config_.frame_interval_ms},
        {"ring_size", config_.ring_size},
        {"telemetry_stride", config_.telemetry_stride},
        {"attempts_count", attempt_index_},
    };
    (void)atomic_write_text(config_.dir / "session.json", obj.dump(2) + "\n");
}

void ReviewSession::update_menu_state(const ReviewMenuState &menu) {
    std::scoped_lock lock(mutex_);
    menu_ = menu;
    if (!attempt_active_) phase_ = "menu";
    write_live_state_locked(true);
}

void ReviewSession::begin_attempt(const ReviewTrackMeta &meta) {
    std::scoped_lock lock(mutex_);
    if (attempt_active_) {
        write_meta_file_locked("superseded", last_state_digest_);
        flush_streams_locked();
        telemetry_out_.close();
        events_out_.close();
        inputs_out_.close();
        frames_out_.close();
    }
    ++attempt_index_;
    track_ = meta;
    if (track_.course_sha256.empty() && !track_.course_file.empty()) {
        track_.course_sha256 = review_file_sha256_hex(track_.course_file);
    }
    const std::string tag =
        !track_.track_id.empty() ? sanitize_tag(track_.track_id)
                                 : ("course_" + std::to_string(track_.course_resource));
    attempt_rel_dir_ = "attempts/attempt_" + format_index(attempt_index_) + "_" + tag;
    attempt_abs_dir_ = config_.dir / attempt_rel_dir_;
    std::error_code ec;
    std::filesystem::create_directories(attempt_abs_dir_, ec);

    telemetry_out_.open(attempt_abs_dir_ / "telemetry.jsonl", std::ios::out | std::ios::trunc);
    events_out_.open(attempt_abs_dir_ / "events.jsonl", std::ios::out | std::ios::trunc);
    inputs_out_.open(attempt_abs_dir_ / "inputs.jsonl", std::ios::out | std::ios::trunc);
    frames_out_.open(attempt_abs_dir_ / "frames.jsonl", std::ios::out | std::ios::trunc);

    detector_.reset();
    recent_events_.clear();
    last_input_.reset();
    input_count_ = 0U;
    paused_ = false;
    has_last_sample_ = false;
    last_sample_ = {};
    last_state_digest_ = meta.initial_state_digest;
    attempt_start_ts_ms_ = review_now_epoch_ms();
    attempt_end_ts_ms_ = 0;
    phase_ = "countdown";
    attempt_active_ = true;

    write_session_file_locked();
    write_meta_file_locked("active", 0U);
    write_live_state_locked(true);
}

void ReviewSession::append_event_locked(const ReviewEvent &ev) {
    if (events_out_.is_open()) {
        events_out_ << review_event_to_json(ev) << '\n';
        events_out_.flush();
    }
    recent_events_.push_back(ev);
    if (recent_events_.size() > 24U) {
        recent_events_.erase(recent_events_.begin());
    }
    const std::int64_t now_ms = review_now_monotonic_ms();
    if (ev.wants_frame && now_ms - last_event_frame_ms_ >= 250) {
        last_event_frame_ms_ = now_ms;
        queue_frame_locked("event:" + ev.type, "snapshot", false);
    }
}

void ReviewSession::observe_tick(const ReviewTickSample &sample) {
    std::scoped_lock lock(mutex_);
    if (!attempt_active_) return;
    last_sample_ = sample;
    has_last_sample_ = true;
    phase_ = paused_ ? "paused" : sample.phase;

    // Lossless input transition logging (exact float bits).
    const ReviewInputTransition cur{sample.attempt_tick, sample.input_steering,
                                    sample.input_throttle, sample.input_buttons};
    if (!last_input_ || !cur.same_input(*last_input_)) {
        last_input_ = cur;
        ++input_count_;
        if (inputs_out_.is_open()) {
            inputs_out_ << serialize_review_input_transition(cur) << '\n';
        }
    }

    // Subsampled telemetry stream (always write tick 0).
    const std::uint64_t stride = std::max<std::uint64_t>(1U, config_.telemetry_stride);
    if (telemetry_out_.is_open() && (sample.attempt_tick == 0U || sample.attempt_tick % stride == 0U)) {
        telemetry_out_ << review_sample_to_json(sample) << '\n';
    }

    // Anomaly detection on every single 120 Hz tick.
    const auto events = detector_.observe(sample);
    for (const auto &ev : events) {
        append_event_locked(ev);
    }
    if (!events.empty()) {
        write_live_state_locked(true);
    } else {
        write_live_state_locked(false);
    }
}

void ReviewSession::on_pause(bool paused, std::uint64_t attempt_tick, std::uint64_t sim_tick) {
    std::scoped_lock lock(mutex_);
    if (!attempt_active_) return;
    paused_ = paused;
    phase_ = paused ? "paused" : (has_last_sample_ ? last_sample_.phase : "racing");
    ReviewTickSample s = last_sample_;
    s.ts_ms = review_now_epoch_ms();
    s.attempt_tick = attempt_tick;
    s.sim_tick = sim_tick;
    s.phase = phase_;
    ReviewEvent ev{
        .seq = 0U,
        .ts_ms = s.ts_ms,
        .attempt_tick = attempt_tick,
        .sim_tick = sim_tick,
        .type = paused ? "pause_enter" : "pause_exit",
        .severity = "info",
        .wants_frame = paused,
        .pos_x = s.pos_x,
        .pos_y = s.pos_y,
        .pos_z = s.pos_z,
        .u = s.u,
        .v = s.v,
        .face_id = s.face_id,
        .surface = std::string(review_surface_name(s.face_flags)),
        .layer = s.layer,
        .detail_json = "{}",
    };
    if (events_out_.is_open()) {
        events_out_ << review_event_to_json(ev) << '\n';
        events_out_.flush();
    }
    recent_events_.push_back(ev);
    if (recent_events_.size() > 24U) recent_events_.erase(recent_events_.begin());
    if (paused) {
        queue_frame_locked("pause", "snapshot", false);
    }
    flush_streams_locked();
    write_live_state_locked(true);
}

void ReviewSession::on_bookmark(std::string_view label, bool wants_frame,
                                std::string_view ipc_id) {
    std::scoped_lock lock(mutex_);
    const std::int64_t ts = review_now_epoch_ms();
    ReviewEvent ev{
        .seq = 0U,
        .ts_ms = ts,
        .attempt_tick = has_last_sample_ ? last_sample_.attempt_tick : 0U,
        .sim_tick = has_last_sample_ ? last_sample_.sim_tick : 0U,
        .type = "manual_bookmark",
        .severity = "info",
        .wants_frame = wants_frame,
        .pos_x = has_last_sample_ ? last_sample_.pos_x : 0.0,
        .pos_y = has_last_sample_ ? last_sample_.pos_y : 0.0,
        .pos_z = has_last_sample_ ? last_sample_.pos_z : 0.0,
        .u = has_last_sample_ ? last_sample_.u : 0.0,
        .v = has_last_sample_ ? last_sample_.v : 0.0,
        .face_id = has_last_sample_ ? last_sample_.face_id : -1,
        .surface = has_last_sample_ ? std::string(review_surface_name(last_sample_.face_flags))
                                    : std::string{},
        .layer = has_last_sample_ ? last_sample_.layer : 0,
        .detail_json = Json{{"label", std::string(label)}}.dump(),
    };
    if (events_out_.is_open()) {
        events_out_ << review_event_to_json(ev) << '\n';
        events_out_.flush();
    }
    if (attempt_active_) {
        recent_events_.push_back(ev);
        if (recent_events_.size() > 24U) recent_events_.erase(recent_events_.begin());
    }
    if (wants_frame) {
        queue_frame_locked("bookmark", "snapshot", false, std::string(ipc_id), std::string(label));
    }
    write_live_state_locked(true);
}

void ReviewSession::end_attempt(std::string_view outcome, std::uint64_t final_state_digest,
                                std::int32_t finish_ticks) {
    std::scoped_lock lock(mutex_);
    if (!attempt_active_) return;
    if (outcome == "finished") {
        detector_.mark_finished(finish_ticks);
        queue_frame_locked("finish", "snapshot", false);
    }
    attempt_end_ts_ms_ = review_now_epoch_ms();
    last_state_digest_ = final_state_digest;
    write_meta_file_locked(std::string(outcome), final_state_digest);
    flush_streams_locked();
    telemetry_out_.close();
    events_out_.close();
    inputs_out_.close();
    frames_out_.close();
    attempt_active_ = false;
    paused_ = false;
    phase_ = "menu";
    write_live_state_locked(true);
}

void ReviewSession::flush_streams_locked() {
    if (telemetry_out_.is_open()) telemetry_out_.flush();
    if (events_out_.is_open()) events_out_.flush();
    if (inputs_out_.is_open()) inputs_out_.flush();
    if (frames_out_.is_open()) frames_out_.flush();
}

void ReviewSession::write_meta_file_locked(const std::string &outcome,
                                           std::uint64_t final_state_digest) {
    Json meta{
        {"schema", kReviewSchemaVersion},
        {"session_id", session_id_},
        {"attempt_index", attempt_index_},
        {"attempt_dir", attempt_rel_dir_},
        {"outcome", outcome},
        {"started_ts_ms", attempt_start_ts_ms_},
        {"ended_ts_ms", attempt_end_ts_ms_},
        {"track",
         {
             {"course_resource", track_.course_resource},
             {"experimental", track_.experimental},
             {"track_index", track_.track_index},
             {"track_number", track_.track_number},
             {"track_id", track_.track_id},
             {"track_name", track_.track_name},
             {"series_name", track_.series_name},
             {"course_file", platform::utf8(track_.course_file)},
             {"course_sha256", track_.course_sha256},
             {"laps", track_.laps},
             {"time_trial", track_.time_trial},
             {"seams", seams_to_json(track_.seams)},
         }},
        {"car",
         {
             {"model", track_.car_model},
             {"variant", track_.car_variant},
             {"name", track_.car_name},
         }},
        {"display",
         {
             {"enhanced_graphics", track_.enhanced_graphics},
             {"resolution_w", track_.resolution_w},
             {"resolution_h", track_.resolution_h},
             {"car_graphics", track_.car_graphics},
             {"realistic_car_shadow", track_.realistic_car_shadow},
         }},
        {"replay",
         {
             {"start_sim_tick", track_.start_sim_tick},
             {"initial_state_digest", std::to_string(track_.initial_state_digest)},
             {"final_state_digest", std::to_string(final_state_digest)},
             {"total_attempt_ticks", has_last_sample_ ? last_sample_.attempt_tick + 1U : 0U},
             {"input_transitions", input_count_},
             {"inputs_file", "inputs.jsonl"},
         }},
        {"summary", summary_to_json_obj(detector_.summary())},
    };
    (void)atomic_write_text(attempt_abs_dir_ / "meta.json", meta.dump(2) + "\n");
}

void ReviewSession::write_live_state_locked(bool force) {
    const std::int64_t now_mono = review_now_monotonic_ms();
    if (!force && now_mono - last_live_write_ms_ < 100) return;
    last_live_write_ms_ = now_mono;

    Json events = Json::array();
    const std::size_t start = recent_events_.size() > 10U ? recent_events_.size() - 10U : 0U;
    for (std::size_t i = start; i < recent_events_.size(); ++i) {
        events.push_back(event_to_json_obj(recent_events_[i]));
    }
    Json live{
        {"schema", kReviewSchemaVersion},
        {"session_id", session_id_},
        {"ts_ms", review_now_epoch_ms()},
        {"phase", phase_},
        {"attempt_active", attempt_active_},
        {"attempt_index", attempt_index_},
        {"attempt_dir", attempt_rel_dir_},
        {"last_frame", last_frame_rel_path_},
        {"menu",
         {
             {"screen", menu_.screen},
             {"experimental_open", menu_.experimental_open},
             {"track_index", menu_.track_index},
             {"track_id", menu_.track_id},
             {"track_name", menu_.track_name},
             {"series_name", menu_.series_name},
             {"selected_model", menu_.selected_model},
             {"selected_variant", menu_.selected_variant},
             {"enhanced_graphics", menu_.enhanced_graphics},
             {"resolution_w", menu_.resolution_w},
             {"resolution_h", menu_.resolution_h},
         }},
        {"track",
         {
             {"course_resource", track_.course_resource},
             {"experimental", track_.experimental},
             {"track_index", track_.track_index},
             {"track_number", track_.track_number},
             {"track_id", track_.track_id},
             {"track_name", track_.track_name},
             {"series_name", track_.series_name},
             {"laps", track_.laps},
             {"car_model", track_.car_model},
             {"car_variant", track_.car_variant},
             {"car_name", track_.car_name},
         }},
        {"sample", has_last_sample_ ? sample_to_json_obj(last_sample_) : Json(nullptr)},
        {"summary", summary_to_json_obj(detector_.summary())},
        {"recent_events", events},
    };
    (void)atomic_write_text(config_.dir / "live_state.json", live.dump() + "\n");
}

std::string ReviewSession::make_snapshot_filename_locked(std::string_view tag) const {
    return "snapshots/snap_" + format_index(attempt_index_) + "_" +
           format_index(has_last_sample_ ? last_sample_.attempt_tick : 0U, 6) + "_" +
           sanitize_tag(tag) + "_" + format_index(snapshot_seq_, 3) + ".ppm";
}

std::string ReviewSession::make_ring_filename_locked() const {
    return "ring/ring_" + format_index(ring_seq_, 6) + ".ppm";
}

void ReviewSession::queue_frame_locked(std::string reason, std::string kind,
                                       bool downscale_if_large, std::string ipc_id,
                                       std::string ipc_label) {
    ++snapshot_seq_;
    const std::string rel =
        kind == "ring" ? make_ring_filename_locked() : make_snapshot_filename_locked(reason);
    ReviewFrameRequest req;
    req.reason = std::move(reason);
    req.kind = std::move(kind);
    req.output_path = config_.dir / rel;
    req.attempt_index = attempt_index_;
    req.attempt_dir = attempt_rel_dir_;
    req.attempt_tick = has_last_sample_ ? last_sample_.attempt_tick : 0U;
    req.sim_tick = has_last_sample_ ? last_sample_.sim_tick : 0U;
    req.ts_ms = review_now_epoch_ms();
    req.u = has_last_sample_ ? last_sample_.u : 0.0;
    req.v = has_last_sample_ ? last_sample_.v : 0.0;
    req.downscale_if_large = downscale_if_large;
    req.ipc_id = std::move(ipc_id);
    req.ipc_label = std::move(ipc_label);
    if (pending_frames_.size() >= 4U) {
        // Keep high-priority requests (IPC / bookmark / pause / finish) over old event ones.
        auto it = std::find_if(pending_frames_.begin(), pending_frames_.end(),
                               [](const auto &r) { return r.ipc_id.empty() && r.kind == "ring"; });
        if (it != pending_frames_.end()) pending_frames_.erase(it);
        else pending_frames_.erase(pending_frames_.begin());
    }
    pending_frames_.push_back(std::move(req));
}

std::optional<ReviewFrameRequest> ReviewSession::poll_command(bool in_menu) {
    const std::int64_t now_mono = review_now_monotonic_ms();
    std::vector<ReviewIpcCommand> commands;
    {
        std::scoped_lock lock(mutex_);
        if (now_mono - last_ipc_poll_ms_ < 100) return std::nullopt;
        last_ipc_poll_ms_ = now_mono;
        std::error_code ec;
        const auto cmd_dir = config_.dir / "commands";
        if (!std::filesystem::is_directory(cmd_dir, ec)) return std::nullopt;
        std::vector<std::filesystem::path> files;
        for (const auto &entry : std::filesystem::directory_iterator(cmd_dir, ec)) {
            if (!entry.is_regular_file()) continue;
            const auto name = platform::utf8(entry.path().filename());
            if (name.starts_with("req_") && name.ends_with(".json")) {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const auto &path : files) {
            const auto text = platform::read_text(path, 65536U);
            std::filesystem::remove(path, ec);
            if (!text) continue;
            const auto parsed = Json::parse(*text, nullptr, false);
            if (parsed.is_discarded() || !parsed.is_object()) continue;
            ReviewIpcCommand c;
            c.id = parsed.value("id", std::string{});
            c.cmd = parsed.value("cmd", std::string{});
            c.label = parsed.value("label", std::string{});
            c.ts_ms = parsed.value("ts_ms", review_now_epoch_ms());
            if (!c.id.empty() && !c.cmd.empty()) commands.push_back(std::move(c));
        }
    }
    std::string ping_phase;
    std::uint64_t ping_attempt{};
    {
        std::scoped_lock lock(mutex_);
        ping_phase = phase_;
        ping_attempt = attempt_index_;
    }
    std::optional<ReviewFrameRequest> immediate_menu_request;
    for (const auto &c : commands) {
        if (c.cmd == "ping") {
            Json detail{{"phase", ping_phase}, {"attempt_index", ping_attempt}};
            write_ipc_ack(c.id, true, c.cmd, detail.dump());
        } else if (c.cmd == "snapshot") {
            if (in_menu) {
                std::scoped_lock lock(mutex_);
                queue_frame_locked("ipc_snapshot", "snapshot", false, c.id, c.label);
                immediate_menu_request = pending_frames_.back();
                pending_frames_.pop_back();
            } else {
                std::scoped_lock lock(mutex_);
                queue_frame_locked("ipc_snapshot", "snapshot", false, c.id, c.label);
            }
        } else if (c.cmd == "bookmark") {
            on_bookmark(c.label.empty() ? "voice_bookmark" : c.label, !in_menu, c.id);
            if (in_menu) {
                write_ipc_ack(c.id, true, c.cmd,
                              Json{{"note", "bookmarked in menu"}}.dump());
            }
        } else {
            write_ipc_ack(c.id, false, c.cmd, Json{{"error", "unknown command"}}.dump());
        }
    }
    return immediate_menu_request;
}

std::optional<ReviewFrameRequest> ReviewSession::take_frame_request(std::int64_t now_ms,
                                                                    bool allow_periodic,
                                                                    bool force_pause,
                                                                    bool force_finish) {
    std::scoped_lock lock(mutex_);
    if (force_pause) {
        auto it = std::find_if(pending_frames_.begin(), pending_frames_.end(),
                               [](const auto &r) { return r.reason == "pause"; });
        if (it != pending_frames_.end()) {
            auto req = std::move(*it);
            pending_frames_.erase(it);
            return req;
        }
    }
    if (force_finish) {
        auto it = std::find_if(pending_frames_.begin(), pending_frames_.end(),
                               [](const auto &r) { return r.reason == "finish"; });
        if (it != pending_frames_.end()) {
            auto req = std::move(*it);
            pending_frames_.erase(it);
            return req;
        }
    }
    if (!pending_frames_.empty()) {
        auto req = std::move(pending_frames_.front());
        pending_frames_.erase(pending_frames_.begin());
        return req;
    }
    if (allow_periodic && attempt_active_ && !paused_ &&
        now_ms - last_periodic_frame_ms_ >= config_.frame_interval_ms) {
        last_periodic_frame_ms_ = now_ms;
        ++ring_seq_;
        ReviewFrameRequest req;
        req.reason = "periodic";
        req.kind = "ring";
        req.output_path = config_.dir / make_ring_filename_locked();
        req.attempt_index = attempt_index_;
        req.attempt_dir = attempt_rel_dir_;
        req.attempt_tick = has_last_sample_ ? last_sample_.attempt_tick : 0U;
        req.sim_tick = has_last_sample_ ? last_sample_.sim_tick : 0U;
        req.ts_ms = review_now_epoch_ms();
        req.u = has_last_sample_ ? last_sample_.u : 0.0;
        req.v = has_last_sample_ ? last_sample_.v : 0.0;
        req.downscale_if_large = true;
        return req;
    }
    return std::nullopt;
}

void ReviewSession::prune_ring_locked() {
    while (ring_files_.size() > config_.ring_size) {
        std::error_code ec;
        std::filesystem::remove(ring_files_.front(), ec);
        ring_files_.erase(ring_files_.begin());
    }
}

void ReviewSession::record_captured_frame(const ReviewFrameRequest &request, int width, int height,
                                          bool ok, std::string_view error) {
    {
        std::scoped_lock lock(mutex_);
        std::error_code ec;
        const auto rel_path =
            std::filesystem::relative(request.output_path, config_.dir, ec);
        const std::string rel = ec ? platform::utf8(request.output_path) : platform::utf8(rel_path);
        if (ok) {
            last_frame_rel_path_ = rel;
            if (request.kind == "ring") {
                ring_files_.push_back(request.output_path);
                prune_ring_locked();
            }
            if (!request.attempt_dir.empty()) {
                Json row{
                    {"ts_ms", request.ts_ms},
                    {"attempt_tick", request.attempt_tick},
                    {"sim_tick", request.sim_tick},
                    {"reason", request.reason},
                    {"kind", request.kind},
                    {"path", rel},
                    {"width", width},
                    {"height", height},
                    {"u", request.u},
                    {"v", request.v},
                };
                if (attempt_active_ && request.attempt_index == attempt_index_ &&
                    frames_out_.is_open()) {
                    frames_out_ << row.dump() << '\n';
                    frames_out_.flush();
                } else {
                    std::ofstream late(config_.dir / request.attempt_dir / "frames.jsonl",
                                       std::ios::out | std::ios::app);
                    if (late) late << row.dump() << '\n';
                }
            }
            write_live_state_locked(request.kind != "ring");
        }
    }
    if (!request.ipc_id.empty()) {
        std::error_code ec;
        const auto rel_path =
            std::filesystem::relative(request.output_path, config_.dir, ec);
        const std::string rel = ec ? platform::utf8(request.output_path) : platform::utf8(rel_path);
        Json detail{
            {"path", rel},
            {"width", width},
            {"height", height},
            {"attempt_index", request.attempt_index},
            {"attempt_tick", request.attempt_tick},
            {"sim_tick", request.sim_tick},
            {"label", request.ipc_label},
        };
        if (!ok) detail["error"] = std::string(error);
        write_ipc_ack(request.ipc_id, ok, request.reason == "bookmark" ? "bookmark" : "snapshot",
                      detail.dump());
    }
}

void ReviewSession::write_ipc_ack(std::string_view id, bool ok, std::string_view cmd,
                                  std::string_view detail_json) {
    Json detail = Json::object();
    if (!detail_json.empty()) {
        const auto parsed = Json::parse(detail_json, nullptr, false);
        if (!parsed.is_discarded()) detail = parsed;
    }
    Json ack{
        {"id", std::string(id)},
        {"ok", ok},
        {"cmd", std::string(cmd)},
        {"ts_ms", review_now_epoch_ms()},
        {"detail", detail},
    };
    const auto safe_id = sanitize_tag(id, 64U);
    (void)atomic_write_text(config_.dir / "commands" / ("ack_" + safe_id + ".json"),
                            ack.dump() + "\n");
}

bool ReviewSession::has_active_attempt() const noexcept {
    std::scoped_lock lock(mutex_);
    return attempt_active_;
}

std::uint64_t ReviewSession::current_attempt_index() const noexcept {
    std::scoped_lock lock(mutex_);
    return attempt_index_;
}

std::size_t ReviewSession::current_input_count() const noexcept {
    std::scoped_lock lock(mutex_);
    return input_count_;
}

ReviewAttemptSummary ReviewSession::current_summary() const {
    std::scoped_lock lock(mutex_);
    return detector_.summary();
}

} // namespace mcr::app
