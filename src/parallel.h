// Runs work(0) to work(count - 1) on up to maxWorkers threads and waits until everything is done.
#pragma once
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

template <class Work>
void parallelFor(int count, const Work& work, int maxWorkers = 16) {
    std::atomic<int> next{0};
    std::vector<std::thread> threads;
    for (int i = std::clamp(int(std::thread::hardware_concurrency()), 1, maxWorkers); i > 0; --i)
        threads.emplace_back([&] { for (int n; (n = next++) < count;) work(n); });
    for (std::thread& thread : threads) thread.join();
}
