#pragma once
#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

// All stripes belong to the current field. The game only advances after its
// last stripe finishes, so workers see one immutable snapshot of video memory.
class ScanlineWorkers {
public:
    explicit ScanlineWorkers(unsigned limit = 4) {
        const unsigned total = std::clamp(std::thread::hardware_concurrency(), 1u, std::max(1u, limit));
        workers.reserve(total - 1);
        for (unsigned i = 1; i < total; ++i) {
            try {
                workers.emplace_back([this, i] { worker(i); });
            } catch (const std::system_error&) {
                break; // Use the threads the host could start.
            }
        }
    }

    unsigned count() const { return unsigned(workers.size()) + 1; }

    ~ScanlineWorkers() {
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        start.notify_all();
        for (auto& thread : workers) thread.join();
    }

    template<class Draw>
    void render(int height, const Draw& draw) {
        if (workers.empty()) { draw(0, height); return; }
        const int total = int(workers.size()) + 1;
        {
            std::lock_guard lock(mutex);
            lines = height;
            context = &draw;
            run = [](const void* job, int from, int to) { (*static_cast<const Draw*>(job))(from, to); };
            remaining = int(workers.size());
            ++generation;
        }
        start.notify_all();
        draw(0, height / total);
        std::unique_lock lock(mutex);
        done.wait(lock, [&] { return remaining == 0; });
    }

private:
    void worker(unsigned stripe) {
        uint64_t seen = 0;
        std::unique_lock lock(mutex);
        for (;;) {
            start.wait(lock, [&] { return stopping || generation != seen; });
            if (stopping) return;
            seen = generation;
            const int total = int(workers.size()) + 1;
            const int from = lines * int(stripe) / total, to = lines * int(stripe + 1) / total;
            lock.unlock();
            run(context, from, to);
            lock.lock();
            if (--remaining == 0) done.notify_one();
        }
    }

    std::vector<std::thread> workers;
    std::mutex mutex;
    std::condition_variable start, done;
    uint64_t generation = 0;
    int lines = 0, remaining = 0;
    bool stopping = false;
    const void* context = nullptr;
    void (*run)(const void*, int, int) = nullptr;
};
