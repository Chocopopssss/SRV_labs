#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

template <typename T>
class VersionedLockFreeStack {
public:
    struct Node {
        T value;
        std::shared_ptr<const Node> next;

        Node(T v, std::shared_ptr<const Node> n)
            : value(std::move(v)), next(std::move(n)) {
        }
    };

    struct HeadState {
        std::shared_ptr<const Node> head;
        std::uint64_t version{ 0 };

        HeadState(std::shared_ptr<const Node> h, std::uint64_t v)
            : head(std::move(h)), version(v) {
        }
    };

    struct Snapshot {
        std::uint64_t version{ 0 };
        std::vector<T> items;
    };

    VersionedLockFreeStack() {
        auto initial = std::make_shared<const HeadState>(nullptr, 0);
        std::atomic_store_explicit(&state_, std::move(initial), std::memory_order_release);
    }

    VersionedLockFreeStack(const VersionedLockFreeStack&) = delete;
    VersionedLockFreeStack& operator=(const VersionedLockFreeStack&) = delete;

    std::uint64_t push(const T& value) {
        auto current = std::atomic_load_explicit(&state_, std::memory_order_acquire);
        while (true) {
            const std::uint64_t next_ver = current->version + 1;
            auto new_node = std::make_shared<const Node>(value, current->head);
            auto next_state = std::make_shared<const HeadState>(std::move(new_node), next_ver);

            if (std::atomic_compare_exchange_strong_explicit(
                &state_,
                &current,
                next_state,
                std::memory_order_release,
                std::memory_order_acquire)) {
                return next_ver;
            }
        }
    }

    bool pop(T& out_value, std::uint64_t& out_version) {
        auto current = std::atomic_load_explicit(&state_, std::memory_order_acquire);
        while (true) {
            if (!current->head) {
                return false;
            }
            const std::uint64_t next_ver = current->version + 1;
            auto next_state = std::make_shared<const HeadState>(current->head->next, next_ver);
            const T popped_value = current->head->value;

            if (std::atomic_compare_exchange_strong_explicit(
                &state_,
                &current,
                next_state,
                std::memory_order_release,
                std::memory_order_acquire)) {
                out_value = popped_value;
                out_version = next_ver;
                return true;
            }
        }
    }

    Snapshot read_snapshot() const {
        auto snap_state = std::atomic_load_explicit(&state_, std::memory_order_acquire);
        Snapshot result;
        result.version = snap_state->version;

        for (auto cur = snap_state->head; cur != nullptr; cur = cur->next) {
            result.items.push_back(cur->value);
        }
        return result;
    }

    std::uint64_t current_version() const {
        auto snap_state = std::atomic_load_explicit(&state_, std::memory_order_acquire);
        return snap_state->version;
    }

    void request_stop() noexcept {
        stopped_.store(true, std::memory_order_release);
    }

    bool is_stopped() const noexcept {
        return stopped_.load(std::memory_order_acquire);
    }

private:
    std::shared_ptr<const HeadState> state_;
    std::atomic<bool> stopped_{ false };
};