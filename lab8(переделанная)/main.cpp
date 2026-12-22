#include "lock_free_stack.hpp"
#include "position.hpp"
#include "validator.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

int main() {
    constexpr int N = 40;
    constexpr double h = 4.0 / static_cast<double>(N);
    constexpr double eps = 1e-9;
    constexpr std::size_t kReaders = 4;
    constexpr auto kDuration = std::chrono::seconds(30);
    constexpr std::uint64_t kSeed = 20261220ULL;

    using Stack = VersionedLockFreeStack<Position>;
    // 5 слотов в hazard_states_ / hazard_nodes_: слот 0 Ч писатель при проверке вершины, слоты 1..4 Ч читатели.
    constexpr std::size_t kWriterSlot = 0;
    constexpr std::size_t kTotalSlots = kReaders + 1;
    Stack stack(kTotalSlots);

    std::cout << "sizeof(VersionHead*): " << sizeof(const Stack::VersionHead*) << "\n";
    std::cout << "state_ is_lock_free(): " << stack.is_state_lock_free() << "\n";
    std::cout << "is_always_lock_free: " << Stack::is_state_always_lock_free() << "\n";

    std::atomic<std::uint64_t> versions_created{ 0 };
    std::atomic<std::uint64_t> anomalies_detected{ 0 };
    std::atomic<std::uint64_t> reader_reads[kReaders]{};
    std::mutex io_mutex;

    std::thread writer([&]() {
        std::mt19937_64 rng(kSeed);
        std::uniform_int_distribution<int> pop_dist(1, 5);

        int step_index = 0;

        while (!stack.is_stopped()) {
            const double x = 4.0 * static_cast<double>(step_index) / static_cast<double>(N);
            const Position pos{ x, parabola_y(x) };
            const std::uint64_t ver = stack.push(pos);
            versions_created.store(ver, std::memory_order_relaxed);

            if (step_index >= N) {
                const int pops = pop_dist(rng);
                Position discarded{};
                std::uint64_t pop_ver = 0;
                for (int i = 0; i < pops; ++i) {
                    if (!stack.pop(discarded, pop_ver)) {
                        step_index = 0;
                        break;
                    }
                    versions_created.store(pop_ver, std::memory_order_relaxed);
                }

                Stack::VersionedView view{};
                if (!stack.acquire_latest_view(kWriterSlot, 0, view)) {
                    break;
                }
                if (view.head == nullptr) {
                    step_index = 0;
                }
                else {
                    const double top_x = view.head->value.x;
                    int approx_idx = static_cast<int>(std::llround(top_x / h)) + 1;
                    if (approx_idx > N) {
                        approx_idx = 0;
                    }
                    step_index = approx_idx;
                }
                stack.release_view(view);
            }
            else {
                ++step_index;
            }
        }
        });

    std::vector<std::thread> readers;
    readers.reserve(kReaders);

    for (std::size_t r = 0; r < kReaders; ++r) {
        readers.emplace_back([&, r]() {
            const std::size_t slot = r + 1;
            std::uint64_t last_seen_version = 0;

            while (!stack.is_stopped()) {
                Stack::VersionedView view{};
                if (!stack.acquire_latest_view(slot, last_seen_version, view)) {
                    std::this_thread::yield();
                    continue;
                }

                last_seen_version = view.version;
                reader_reads[r].fetch_add(1, std::memory_order_relaxed);

                const ValidationResult res = validate_chain(
                    view.head,
                    h,
                    [&](const Stack::Node* next) {
                        stack.protect_node(slot, next);
                    },
                    eps);

                if (!res.ok) {
                    anomalies_detected.fetch_add(1, std::memory_order_relaxed);
                    std::lock_guard<std::mutex> lock(io_mutex);
                    std::cerr << "[ANOMALY] reader=" << r
                        << " ver=" << view.version
                        << " reason=" << res.reason
                        << " dx=" << std::fixed << std::setprecision(6) << res.dx
                        << " expected=" << res.expected_dx << "\n";
                }

                stack.release_view(view);
            }
            });
    }

    std::this_thread::sleep_for(kDuration);
    stack.request_stop();

    writer.join();
    for (auto& t : readers) {
        t.join();
    }

    std::cout << "Versions created: " << versions_created.load(std::memory_order_relaxed) << "\n";
    std::cout << "Anomalies detected: " << anomalies_detected.load(std::memory_order_relaxed) << "\n";
    for (std::size_t r = 0; r < kReaders; ++r) {
        std::cout << "Reader " << r << " reads: "
            << reader_reads[r].load(std::memory_order_relaxed) << "\n";
    }

    return 0;
}