// PC: splits [0, n) into one range per core, f(begin, end) on each.
#pragma once

#include <algorithm>
#include <thread>
#include <vector>

template <class F> void parallel_ranges(int n, const F& f) {
    int parts = std::clamp(int(std::thread::hardware_concurrency()), 1, 8);
    std::vector<std::thread> threads;
    for (int i = 1; i < parts; i++) threads.emplace_back([&f, i, n, parts] { f(n * i / parts, n * (i + 1) / parts); });
    f(0, n / parts);
    for (std::thread& t : threads) t.join();
}
