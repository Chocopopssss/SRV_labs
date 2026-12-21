#include "lock_free_stack.hpp"
#include "position.hpp"
#include "validator.hpp"

#include <atomic>
#include <chrono>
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
    constexpr int kReaders = 4;
    constexpr auto kDuration = std::chrono::seconds(30);
    constexpr std::uint64_t kSeed = 20261220ULL;

    VersionedLockFreeStack<Position> stack;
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

                auto snap = stack.read_snapshot();
                if (snap.items.empty()) {
                    step_index = 0;
                }
                else {
                    const double top_x = snap.items.front().x;
                    int approx_idx = static_cast<int>(std::llround(top_x / h)) + 1;
                    if (approx_idx > N) {
                        approx_idx = 0;
                    }
                    step_index = approx_idx;
                }
            }
            else {
                ++step_index;
            }
        }
        });

    std::vector<std::thread> readers;
    readers.reserve(kReaders);

    for (int r = 0; r < kReaders; ++r) {
        readers.emplace_back([&, r]() {
            std::uint64_t last_seen_version = 0;
            while (!stack.is_stopped()) {
                auto snap = stack.read_snapshot();
                if (snap.version == last_seen_version) {
                    std::this_thread::yield();
                    continue;
                }
                last_seen_version = snap.version;
                reader_reads[r].fetch_add(1, std::memory_order_relaxed);

                const ValidationResult res = validate_snapshot(snap.items, h, eps);
                if (!res.ok) {
                    anomalies_detected.fetch_add(1, std::memory_order_relaxed);
                    std::lock_guard<std::mutex> lock(io_mutex);
                    std::cerr << "[ANOMALY] reader=" << r
                        << " ver=" << snap.version
                        << " reason=" << res.reason
                        << " dx=" << std::fixed << std::setprecision(6) << res.dx
                        << " expected=" << res.expected_dx << "\n";
                }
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
    for (int r = 0; r < kReaders; ++r) {
        std::cout << "Reader " << r << " reads: "
            << reader_reads[r].load(std::memory_order_relaxed) << "\n";
    }

    return 0;
}