#pragma once

#include "mcr/lan/protocol.hpp"

#include <deque>
#include <map>
#include <vector>

namespace mcr::lan {

struct Outgoing {
    PeerId to{};
    Message message;
};

struct Account {
    DriverId driver{};
    std::int32_t credits{};
    std::int32_t points{};
    bool active{true};
    bool operator==(const Account &) const = default;
};

// Calculated independently by each game. The digest also covers standings,
// nonhuman accounts, starts, RNG, progression and event order.
struct Settlement {
    Digest ledger{};
    std::vector<Account> humans;
    bool terminal{};
};

struct Statistics {
    std::uint32_t offered{};
    std::uint32_t published{};
    std::uint32_t consumed{};
    std::uint32_t verified{};
    std::uint32_t substituted{}; // windows with at least one filled-in row
    std::optional<std::uint32_t> mismatch;
    std::size_t peak_output{};
    std::size_t peak_windows{};
};

class Session {
  public:
    static constexpr std::uint64_t timeout_ms = 10000;
    static constexpr std::uint64_t loading_timeout_ms = 45000;
    static constexpr std::uint32_t lead = 2 * ticks_per_input;
    static constexpr std::size_t max_output = 1024;
    // How far a peer may play ahead of the host's windows on a guess, and
    // how much lost time the host makes up after an interruption.
    static constexpr std::uint32_t horizon = 240;
    // Windows a peer may still have to play: as much as the timeout allows.
    static constexpr std::uint32_t backlog = timeout_ms * 120 / 1000;
    // A silent player holds the wheel and pedals for this many windows
    // (0.27 s), then lets go of them.
    static constexpr std::uint32_t hold = 8;

    explicit Session(Compatibility compatibility = {}) : compatibility_(compatibility) {}

    // Call update before entry. Time is monotonic milliseconds supplied by
    // the adapter. Reset after draining the outgoing reason on a local exit.
    void update(std::uint64_t ms);
    void reset();
    [[nodiscard]] bool host(Generation id, std::uint32_t seed, const std::vector<Seat> &seats);
    [[nodiscard]] bool join(Generation id, const std::vector<Seat> &seats);
    void leave(Reason reason = Reason::left);
    void lost(PeerId link, Reason reason = Reason::disconnected);

    // 'link' is the locally assigned connection identity, never derived
    // from untrusted sender bits. Peer IDs are unique in a host generation.
    [[nodiscard]] bool receive(PeerId link, const Message &message);
    [[nodiscard]] std::optional<Outgoing> poll();

    [[nodiscard]] bool act(Action action);
    [[nodiscard]] bool kick(PeerId peer);
    [[nodiscard]] bool choose(Mode mode);
    [[nodiscard]] bool options();
    [[nodiscard]] bool configure(Settings settings);
    [[nodiscard]] bool shop();
    [[nodiscard]] bool course(std::uint8_t track);
    [[nodiscard]] bool launch();
    [[nodiscard]] bool resume();

    [[nodiscard]] bool loaded(Digest setup);
    // `shown` is the next tick on this peer's screen, which can be ahead of
    // the last confirmed window.
    [[nodiscard]] bool needs_input(std::uint32_t shown = 0) const noexcept;
    // The window the next submitted command is meant for.
    [[nodiscard]] std::uint32_t input_tick() const noexcept;
    [[nodiscard]] bool submit(Commands commands);
    // A command sent for a window that has not come back yet.
    [[nodiscard]] const Commands *offered(std::uint32_t tick) const noexcept;
    // The host's race clock, in monotonic microseconds. Windows go out as
    // soon as every command is in; one that is due goes out regardless.
    // A pause stops it. Without these calls the session waits for every command (lockstep).
    void advance(std::uint64_t us);
    // The front window stays immutable until one hash per tick is returned.
    [[nodiscard]] const Bundle *window() const noexcept;
    [[nodiscard]] bool commit(std::array<Digest, ticks_per_input> hashes);
    [[nodiscard]] bool finish(Settlement result);

    [[nodiscard]] bool hosting() const noexcept { return id_ == host_id; }
    [[nodiscard]] PeerId id() const noexcept { return id_; }
    [[nodiscard]] Generation generation() const noexcept { return generation_; }
    [[nodiscard]] std::uint32_t round() const noexcept { return round_; }
    [[nodiscard]] Phase phase() const noexcept;
    [[nodiscard]] Reason reason() const noexcept { return reason_; }
    [[nodiscard]] const Room &room() const noexcept { return room_; }
    [[nodiscard]] const Statistics &stats() const noexcept { return stats_; }
    [[nodiscard]] const Compatibility &compatibility() const noexcept { return compatibility_; }
    [[nodiscard]] std::uint64_t updates() const noexcept { return updates_; }
    [[nodiscard]] bool terminal() const noexcept { return terminal_; }
    // Rows whose drivers the last settlement removed, in room order.
    [[nodiscard]] const std::vector<std::size_t> &disqualified() const noexcept {
        return disqualified_;
    }

  private:
    struct Channel {
        std::uint32_t sent{};
        std::uint32_t received{};
        std::uint64_t last_rx{};
        std::optional<Digest> setup;
        std::deque<Input> inputs;
        Commands held{};          // the last commands used in a window
        std::uint32_t silent{};   // consecutive windows without a new one
        std::deque<Check> checks;
        std::optional<Vote> vote;
    };
    Compatibility compatibility_;
    PeerId id_{};
    DriverId next_driver_{1};
    Generation generation_{};
    std::uint32_t round_{};
    std::uint64_t now_{};
    std::uint64_t last_ping_{};
    std::uint64_t progress_{};
    Phase status_{Phase::browsing};
    Reason reason_{};
    Room room_;
    std::vector<Seat> requested_;
    std::map<PeerId, Channel> channels_;
    std::deque<Outgoing> outgoing_;
    std::deque<Bundle> windows_;
    std::optional<Settlement> proposal_;
    bool terminal_{};
    std::vector<std::size_t> disqualified_;
    Statistics stats_{};
    // Time of the first window's tick, while the host's clock runs.
    std::optional<std::uint64_t> epoch_us_;
    std::optional<std::uint32_t> epoch_tick_; // set until that window is out

    void close(Reason reason);
    void send(PeerId to, Payload payload);
    std::uint64_t updates_{};
    void line(std::string text);
    void publish();
    void revise();
    void all(Phase phase);
    void stage();
    void begin_round();
    void drop(PeerId peer, Reason reason);
    void add(PeerId id, const std::vector<Seat> &seats);
    [[nodiscard]] bool admit(PeerId link, const Message &message, const Hello &hello);
    [[nodiscard]] bool install(std::uint32_t round, const State &state);
    [[nodiscard]] bool apply(PeerId sender, const Request &request);
    [[nodiscard]] bool accept(PeerId sender, const Payload &payload);
    [[nodiscard]] bool collect(PeerId sender, Loaded ready);
    [[nodiscard]] bool collect(PeerId sender, const Input &input);
    [[nodiscard]] bool collect(PeerId sender, const Check &check);
    [[nodiscard]] bool collect(PeerId sender, Vote vote);
    [[nodiscard]] bool deliver(const Bundle &window);
    void distribute();
    void publish_window();
    void forget_guesses();
    [[nodiscard]] bool complete() const;
    void verify();
    void settle();
};

} // namespace mcr::lan
