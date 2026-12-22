#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

template <typename T>
class VersionedLockFreeStack {
public:
    struct Node {
        T value;
        const Node* next{ nullptr };
        std::uint64_t version{ 0 };

        Node(T v, const Node* n, std::uint64_t ver)
            : value(std::move(v)), next(n), version(ver) {
        }
    };

   
    struct VersionHead {
        const Node* head{ nullptr };
        std::uint64_t version{ 0 };
    };

    struct VersionedView {
        std::uint64_t version{ 0 };
        const Node* head{ nullptr };
        const VersionHead* state{ nullptr };
        std::size_t slot{ 0 };
        bool active{ false };
    };

    explicit VersionedLockFreeStack(std::size_t slot_count)
        : hazard_states_(slot_count), hazard_nodes_(slot_count) {
        for (auto& s : hazard_states_) {
            s.store(nullptr, std::memory_order_relaxed);
        }
        for (auto& n : hazard_nodes_) {
            n.store(nullptr, std::memory_order_relaxed);
        }
        VersionHead* initial = new VersionHead{ nullptr, 0 };
        state_.store(initial, std::memory_order_release);
    }

    ~VersionedLockFreeStack() {
        request_stop();

        const VersionHead* cur_state = state_.exchange(nullptr, std::memory_order_acq_rel);
        const Node* cur = cur_state ? cur_state->head : nullptr;
        while (cur != nullptr) {
            const Node* next = cur->next;
            delete cur;
            cur = next;
        }
        delete cur_state;

        for (const VersionHead* s : retired_states_) {
            delete s;
        }
        for (const Node* n : retired_nodes_) {
            delete n;
        }
    }

    VersionedLockFreeStack(const VersionedLockFreeStack&) = delete;
    VersionedLockFreeStack& operator=(const VersionedLockFreeStack&) = delete;

    // ѕроверка lock-free статуса 8-байтного атомарного указател€ на дескриптор версии.
    bool is_state_lock_free() const noexcept {
        return state_.is_lock_free();
    }

    static constexpr bool is_state_always_lock_free() noexcept {
        return std::atomic<const VersionHead*>::is_always_lock_free;
    }

    // ќдна атомарна€ CAS-подмена указател€ на VersionHead публикует и новую голову, и версию.
    std::uint64_t push(const T& value) {
        const VersionHead* expected = state_.load(std::memory_order_acquire);
        while (true) {
            const std::uint64_t next_ver = (expected ? expected->version : 0) + 1;
            const Node* prev_head = expected ? expected->head : nullptr;

            Node* new_node = new Node(value, prev_head, next_ver);
            VersionHead* next_state = new VersionHead{ new_node, next_ver };

            if (state_.compare_exchange_weak(
                expected,
                next_state,
                std::memory_order_acq_rel,
                std::memory_order_acquire)) {
                if (expected != nullptr) {
                    retired_states_.push_back(expected);
                }
                reclaim_safe();
                return next_ver;
            }

            delete next_state;
            delete new_node;
        }
    }

    bool pop(T& out_value, std::uint64_t& out_version) {
        const VersionHead* expected = state_.load(std::memory_order_acquire);
        while (expected != nullptr && expected->head != nullptr) {
            const Node* old_head = expected->head;
            const std::uint64_t next_ver = expected->version + 1;
            VersionHead* next_state = new VersionHead{ old_head->next, next_ver };

            if (state_.compare_exchange_weak(
                expected,
                next_state,
                std::memory_order_acq_rel,
                std::memory_order_acquire)) {
                out_value = old_head->value;
                out_version = next_ver;

                retired_nodes_.push_back(old_head);
                retired_states_.push_back(expected);
                reclaim_safe();
                return true;
            }

            delete next_state;
        }
        return false;
    }

    bool acquire_latest_view(
        std::size_t slot,
        std::uint64_t last_seen_version,
        VersionedView& out_view) {
        auto& hs = hazard_states_.at(slot);
        auto& hn = hazard_nodes_.at(slot);

        while (!is_stopped()) {
            const VersionHead* cur = state_.load(std::memory_order_acquire);
            hs.store(cur, std::memory_order_release);

            const VersionHead* verify = state_.load(std::memory_order_acquire);
            if (cur != verify) {
                continue;
            }
            if (cur == nullptr || cur->head == nullptr || cur->version == last_seen_version) {
                hs.store(nullptr, std::memory_order_release);
                hn.store(nullptr, std::memory_order_release);
                return false;
            }

            hn.store(cur->head, std::memory_order_release);
            out_view = VersionedView{ cur->version, cur->head, cur, slot, true };
            return true;
        }

        hs.store(nullptr, std::memory_order_release);
        hn.store(nullptr, std::memory_order_release);
        return false;
    }

    void protect_node(std::size_t slot, const Node* node) noexcept {
        hazard_nodes_[slot].store(node, std::memory_order_release);
    }

    void release_view(VersionedView& view) noexcept {
        if (view.active) {
            hazard_nodes_[view.slot].store(nullptr, std::memory_order_release);
            hazard_states_[view.slot].store(nullptr, std::memory_order_release);
            view.head = nullptr;
            view.state = nullptr;
            view.active = false;
        }
    }

    std::uint64_t current_version() const noexcept {
        const VersionHead* cur = state_.load(std::memory_order_acquire);
        return cur ? cur->version : 0;
    }

    void request_stop() noexcept {
        stopped_.store(true, std::memory_order_release);
    }

    bool is_stopped() const noexcept {
        return stopped_.load(std::memory_order_acquire);
    }

private:
    bool is_state_protected(const VersionHead* target) const noexcept {
        for (const auto& s : hazard_states_) {
            if (s.load(std::memory_order_acquire) == target) {
                return true;
            }
        }
        return false;
    }

    bool is_node_protected(const Node* target) const noexcept {
        for (const auto& n : hazard_nodes_) {
            if (n.load(std::memory_order_acquire) == target) {
                return true;
            }
        }
        return false;
    }

    void reclaim_safe() {
        if (retired_nodes_.size() >= 64) {
            const VersionHead* cur_state = state_.load(std::memory_order_acquire);
            const Node* cur_head = cur_state ? cur_state->head : nullptr;

            std::vector<const Node*> still_nodes;
            still_nodes.reserve(retired_nodes_.size());
            for (const Node* n : retired_nodes_) {
                if (n == cur_head || is_node_protected(n)) {
                    still_nodes.push_back(n);
                }
                else {
                    delete n;
                }
            }
            retired_nodes_.swap(still_nodes);
        }

        if (retired_states_.size() >= 64) {
            const VersionHead* cur_state = state_.load(std::memory_order_acquire);

            std::vector<const VersionHead*> still_states;
            still_states.reserve(retired_states_.size());
            for (const VersionHead* s : retired_states_) {
                if (s == cur_state || is_state_protected(s)) {
                    still_states.push_back(s);
                }
                else {
                    delete s;
                }
            }
            retired_states_.swap(still_states);
        }
    }

    std::atomic<const VersionHead*> state_{ nullptr };
    std::vector<std::atomic<const VersionHead*>> hazard_states_;
    std::vector<std::atomic<const Node*>> hazard_nodes_;
    std::vector<const VersionHead*> retired_states_;
    std::vector<const Node*> retired_nodes_;
    std::atomic<bool> stopped_{ false };
};