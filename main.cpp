#include "lock_free_stack.hpp"
#include "validator.hpp"
#include <atomic>
#include <chrono>
#include <iostream>
#include <random>
#include <thread>
#include <vector>

int main() {
    constexpr int N = 40;                        // h = 4.0 / N = 0.1
    constexpr double step_h = 4.0 / N;
    constexpr size_t kReaders = 4;
    constexpr auto kDuration = std::chrono::seconds(30);
    constexpr uint64_t kSeed = 20261220ULL;

    lf::VersionedStack<Position> stack(kReaders);
    std::atomic<uint64_t> anomalies{ 0 };
    std::vector<uint64_t> reads_per_thread(kReaders, 0);

    auto start = std::chrono::steady_clock::now();

    std::thread writer([&]() {
        std::mt19937_64 rng(kSeed);
        std::uniform_int_distribution<int> pop_dist(1, 5);
        int index = 0;
        bool popping_phase = false;
        int remaining_pops = 0;

        while (std::chrono::steady_clock::now() - start < kDuration) {
            if (!popping_phase) {
                stack.push(make_parabola_point(index, N));
                if (index == N) {
                    popping_phase = true;
                    remaining_pops = pop_dist(rng);
                }
                else {
                    ++index;
                }
            }
            else {
                if (!stack.pop()) {
                    // Пустой стек не меняется; начинаем с x = 0
                    popping_phase = false;
                    index = 0;
                }
                else if (--remaining_pops <= 0) {
                    popping_phase = false;
                    index = (index < N) ? (index + 1) : 0;
                }
            }
        }
        stack.stop();
        });

    std::vector<std::thread> readers;
    readers.reserve(kReaders);
    for (size_t id = 0; id < kReaders; ++id) {
        readers.emplace_back([&, id]() {
            std::vector<Position> snap;
            uint64_t ver = 0;
            while (stack.read_snapshot(id, snap, ver)) {
                ++reads_per_thread[id];
                auto res = validate_snapshot(snap, step_h, 1e-9);
                if (!res.ok) {
                    ++anomalies;
                    if (anomalies.load() <= 10) {
                        std::cerr << "[ANOMALY] reader=" << id
                            << " ver=" << ver
                            << " reason=" << res.reason << "\n";
                    }
                }
            }
            });
    }

    writer.join();
    for (auto& t : readers) t.join();

    std::cout << "Versions created: " << stack.versions_created() << "\n";
    std::cout << "Anomalies detected: " << anomalies.load() << "\n";
    for (size_t id = 0; id < kReaders; ++id) {
        std::cout << "Reader " << id << " reads: " << reads_per_thread[id] << "\n";
    }
    return 0;
}