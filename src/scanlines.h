#pragma once
#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

// All rows belong to the current field. Any available thread, including the
// game thread, can finish the remaining rows before video memory changes.
class ScanlineWorkers {
public:
    explicit ScanlineWorkers(unsigned limit = 4) {
        const unsigned total = std::clamp(std::thread::hardware_concurrency(), 1u, std::max(1u, limit));
        workers.reserve(total - 1);
        for (unsigned i = 1; i < total; ++i) {
            try {
                workers.emplace_back([this] { worker(); });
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
        if (height <= 1 || workers.empty()) { draw(0, height); return; }
        std::unique_lock lock(mutex);
        next_line = 0;
        lines = unfinished = height;
        const int batches = 4 * int(count());
        rows_per_batch = (height + batches - 1) / batches;
        context = &draw;
        run = [](const void* job, int from, int to) { (*static_cast<const Draw*>(job))(from, to); };
        start.notify_all();
        draw_available(lock);
        done.wait(lock, [&] { return unfinished == 0; });
    }

private:
    void draw_available(std::unique_lock<std::mutex>& lock) {
        while (next_line < lines) {
            const int from = next_line;
            const int to = next_line = std::min(lines, from + rows_per_batch);
            lock.unlock();
            run(context, from, to);
            lock.lock();
            unfinished -= to - from;
            if (!unfinished) done.notify_one();
        }
    }

    void worker() {
        std::unique_lock lock(mutex);
        for (;;) {
            start.wait(lock, [&] { return stopping || next_line < lines; });
            if (stopping) return;
            draw_available(lock);
        }
    }

    std::vector<std::thread> workers;
    std::mutex mutex;
    std::condition_variable start, done;
    int lines = 0, next_line = 0, unfinished = 0, rows_per_batch = 0;
    bool stopping = false;
    const void* context = nullptr;
    void (*run)(const void*, int, int) = nullptr;
};
