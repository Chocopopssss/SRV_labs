#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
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

    struct VersionedHead {
        const Node* head{ nullptr };
        std::uint64_t version{ 0 };
    };

    struct VersionedView {
        std::uint64_t version{ 0 };
        const Node* head{ nullptr };
        std::size_t reader_slot{ 0 };
        bool active{ false };
    };

    explicit VersionedLockFreeStack(std::size_t reader_count)
        : reader_versions_(reader_count) {
        for (auto& slot : reader_versions_) {
            slot.store(0, std::memory_order_relaxed);
        }
        head_.store(VersionedHead{ nullptr, 0 }, std::memory_order_release);
    }

    ~VersionedLockFreeStack() {
        request_stop();

        // ќсвобождаем оставшиес€ узлы текущей цепочки и корзины мусора.
        const Node* cur = head_.load(std::memory_order_acquire).head;
        while (cur != nullptr) {
            const Node* next = cur->next;
            delete cur;
            cur = next;
        }
        for (const Node* n : retired_) {
            delete n;
        }
        for (const Node* n : trash_) {
            delete n;
        }
    }

    VersionedLockFreeStack(const VersionedLockFreeStack&) = delete;
    VersionedLockFreeStack& operator=(const VersionedLockFreeStack&) = delete;

    // явна€ проверка lock-free статуса атомарной версионной головы.
    bool is_head_lock_free() const noexcept {
        return head_.is_lock_free();
    }

    static constexpr bool is_head_always_lock_free() noexcept {
        return std::atomic<VersionedHead>::is_always_lock_free;
    }

    // ¬ызываетс€ единственным потоком-писателем.
    std::uint64_t push(const T& value) {
        const VersionedHead cur = head_.load(std::memory_order_acquire);
        const std::uint64_t next_ver = cur.version + 1;
        Node* new_node = new Node(value, cur.head, next_ver);

        const VersionedHead next_head{ new_node, next_ver };
        head_.store(next_head, std::memory_order_release);

        collect_garbage(next_ver);
        return next_ver;
    }

    // ¬ызываетс€ единственным потоком-писателем.
    bool pop(T& out_value, std::uint64_t& out_version) {
        const VersionedHead cur = head_.load(std::memory_order_acquire);
        if (cur.head == nullptr) {
            return false;
        }

        const Node* old_head = cur.head;
        const std::uint64_t next_ver = cur.version + 1;
        out_value = old_head->value;
        out_version = next_ver;

        const VersionedHead next_head{ old_head->next, next_ver };
        head_.store(next_head, std::memory_order_release);

        retired_.push_back(old_head);
        collect_garbage(next_ver);
        return true;
    }

    // ‘иксирует актуальную версию дл€ читател€ без копировани€ стека в вектор.
    bool acquire_latest_view(std::size_t reader_slot, std::uint64_t last_seen_version, VersionedView& out_view) {
        auto& slot = reader_versions_.at(reader_slot);

        while (!is_stopped()) {
            const VersionedHead snap = head_.load(std::memory_order_acquire);
            if (snap.version == last_seen_version) {
                return false;
            }

            // ѕубликуем за€вленную версию до повторной проверки головы.
            slot.store(snap.version, std::memory_order_release);
            const VersionedHead verify = head_.load(std::memory_order_acquire);

            if (verify.version == snap.version && verify.head == snap.head) {
                out_view = VersionedView{ snap.version, snap.head, reader_slot, true };
                return true;
            }
        }
        return false;
    }

    void release_view(VersionedView& view) noexcept {
        if (view.active) {
            reader_versions_[view.reader_slot].store(0, std::memory_order_release);
            view.head = nullptr;
            view.active = false;
        }
    }

    std::uint64_t current_version() const noexcept {
        return head_.load(std::memory_order_acquire).version;
    }

    void request_stop() noexcept {
        stopped_.store(true, std::memory_order_release);
    }

    bool is_stopped() const noexcept {
        return stopped_.load(std::memory_order_acquire);
    }

private:
    void collect_garbage(std::uint64_t current_version) {
        std::uint64_t min_active_version = current_version;
        for (const auto& slot : reader_versions_) {
            const std::uint64_t v = slot.load(std::memory_order_acquire);
            if (v != 0 && v < min_active_version) {
                min_active_version = v;
            }
        }

        // ѕереносим в trash_ только узлы, верси€ которых строго старше всех активных читателей.
        std::vector<const Node*> still_retired;
        still_retired.reserve(retired_.size());
        for (const Node* n : retired_) {
            if (n->version < min_active_version) {
                trash_.push_back(n);
            }
            else {
                still_retired.push_back(n);
            }
        }
        retired_.swap(still_retired);

        for (const Node* n : trash_) {
            delete n;
        }
        trash_.clear();
    }

    std::atomic<VersionedHead> head_{ VersionedHead{ nullptr, 0 } };
    std::vector<std::atomic<std::uint64_t>> reader_versions_;
    std::vector<const Node*> retired_;
    std::vector<const Node*> trash_;
    std::atomic<bool> stopped_{ false };
};