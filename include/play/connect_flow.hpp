#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>

#include <libchiaking/play_types.hpp>

#include "play/connection_stage.hpp"

namespace akira::play {

class ConnectFlow {
public:
    static constexpr int stageCount = 6;
    using Clock = std::chrono::steady_clock;

    enum class Notice { None, Waking, NotAccepting, Busy, Unanswered, Offline };

    struct Ring {
        std::string label;
        const char* labelKey = nullptr;
        int index = 0;
        int total = 0;
        const char* detailKey = nullptr;
        int waited = 0;
        int patience = 0;
    };

    static ConnectionStage stageOf(libchiaking::play::ConnectStep step);
    static const char* labelKey(ConnectionStage stage);

    void advance(ConnectionStage stage);
    void follow(libchiaking::play::ConnectStep step, bool reconnecting);
    void follow(const libchiaking::play::ConnectProgress& progress, Clock::time_point now = Clock::now());
    static Notice noticeOf(const libchiaking::play::ConnectProgress& progress);
    Notice notice() const;
    void restart(std::chrono::seconds patience = {});
    void connected();
    ConnectionStage stage() const;

    void step(int index, int total, const std::string& label);
    Ring ring(Clock::time_point now = Clock::now()) const;

    [[nodiscard]] bool settle();
    bool settled() const { return done.load(); }
    [[nodiscard]] bool cancel();
    bool cancelled() const { return wasCancelled.load(); }
    [[nodiscard]] std::optional<const char*> failOnRing();
    [[nodiscard]] bool failOnDialog();
    bool showingFailure() const { return failureShown.load(); }
    [[nodiscard]] bool dismiss();

private:
    static const char* noticeKey(Notice notice);
    static const char* detailKey(Notice notice);

    std::atomic<int> current{0};
    std::atomic<int> stepIndex{0};
    std::atomic<int> stepTotal{0};
    std::atomic<bool> stepped{false};
    std::string stepLabel;
    mutable std::mutex stepMutex;
    Notice waitingFor = Notice::None;
    Clock::time_point waitingSince{};
    std::chrono::seconds patience{};
    std::atomic<bool> done{false};
    std::atomic<bool> wasCancelled{false};
    std::atomic<bool> failureShown{false};
    std::atomic<bool> dismissed{false};
};

}
