#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace lf {

    template <typename T>
    struct Node {
        T data{};
        Node* next = nullptr;
        uint64_t version = 0;
    };

    template <typename T>
    class VersionedStack {
    public:
        using NodePtr = Node<T>*;

        explicit VersionedStack(size_t readers_num)
            : subscribers_(readers_num) {
            for (auto& s : subscribers_) {
                s.store(0, std::memory_order_relaxed);
            }
        }

        ~VersionedStack() {
            while (pop()) {}
            for (NodePtr p : trash_) {
                delete p;
            }
        }

        void stop() { stop_flag_.store(true, std::memory_order_release); }
        bool is_stopped() const { return stop_flag_.load(std::memory_order_acquire); }
        uint64_t versions_created() const { return version_.load(std::memory_order_acquire); }

        // Вызывается только 1 пишущим потоком
        void push(const T& value) {
            NodePtr n = new Node<T>();
            n->data = value;
            NodePtr cur_head = head_.load(std::memory_order_acquire);
            uint64_t next_ver = version_.load(std::memory_order_acquire) + 1;
            n->next = cur_head;
            n->version = next_ver;

            head_.store(n, std::memory_order_release);
            version_.store(next_ver, std::memory_order_release);
        }

        bool pop() {
            NodePtr old = head_.load(std::memory_order_acquire);
            if (!old) return false;

            NodePtr next_node = old->next;
            uint64_t next_ver = version_.load(std::memory_order_acquire) + 1;
            if (next_node) {
                next_node->version = next_ver;
            }
            head_.store(next_node, std::memory_order_release);
            version_.store(next_ver, std::memory_order_release);

            collect_trash(old);
            return true;
        }

        // Снимок актуальной версии для читающего потока
        bool read_snapshot(size_t reader_id, std::vector<T>& out, uint64_t& out_ver) {
            out.clear();
            while (!is_stopped()) {
                uint64_t ver = version_.load(std::memory_order_acquire);
                subscribers_[reader_id].store(ver, std::memory_order_release);
                if (ver != version_.load(std::memory_order_acquire)) {
                    continue; // версия успела смениться до фиксации подписки
                }

                NodePtr cur = head_.load(std::memory_order_acquire);
                while (cur != nullptr) {
                    out.push_back(cur->data);
                    cur = cur->next;
                }
                out_ver = ver;
                subscribers_[reader_id].store(0, std::memory_order_release);
                return true;
            }
            subscribers_[reader_id].store(0, std::memory_order_release);
            return false;
        }

    private:
        void collect_trash(NodePtr old) {
            trash_.push_back(old);
            uint64_t min_ver = UINT64_MAX;
            for (const auto& s : subscribers_) {
                uint64_t v = s.load(std::memory_order_acquire);
                if (v != 0 && v < min_ver) {
                    min_ver = v;
                }
            }
            uint64_t active_ver = version_.load(std::memory_order_acquire);
            size_t i = 0;
            while (i < trash_.size()) {
                // Удаляем только узлы старее минимальной читаемой и текущей версии
                if (trash_[i]->version < min_ver && trash_[i]->version < active_ver) {
                    delete trash_[i];
                    trash_.erase(trash_.begin() + static_cast<ptrdiff_t>(i));
                }
                else {
                    ++i;
                }
            }
        }

        std::atomic<NodePtr> head_{ nullptr };
        std::atomic<uint64_t> version_{ 0 };
        std::vector<std::atomic<uint64_t>> subscribers_;
        std::vector<NodePtr> trash_;
        std::atomic<bool> stop_flag_{ false };
    };

} // namespace lf