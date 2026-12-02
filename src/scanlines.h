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
                workers.emplace_back([this] { worker_loop(); });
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
        work_available.notify_all();
        for (auto& thread : workers) thread.join();
    }

    template<class Draw>
    void render(int height, const Draw& draw) {
        if (height <= 1 || workers.empty()) {
            draw(0, height);
            return;
        }
        std::unique_lock lock(mutex);
        next_row = 0;
        row_count = height;
        rows_remaining = height;
        const int batches = 4 * int(count());
        rows_per_batch = (height + batches - 1) / batches;
        context = &draw;
        run = [](const void* job, int first_row, int end_row) { (*static_cast<const Draw*>(job))(first_row, end_row); };
        work_available.notify_all();
        draw_pending_rows(lock);
        frame_finished.wait(lock, [&] { return rows_remaining == 0; });
    }

private:
    void draw_pending_rows(std::unique_lock<std::mutex>& lock) {
        while (next_row < row_count) {
            const int first_row = next_row;
            const int end_row = std::min(row_count, first_row + rows_per_batch);
            next_row = end_row;
            lock.unlock();
            run(context, first_row, end_row);
            lock.lock();
            rows_remaining -= end_row - first_row;
            if (rows_remaining == 0) frame_finished.notify_one();
        }
    }

    void worker_loop() {
        std::unique_lock lock(mutex);
        for (;;) {
            work_available.wait(lock, [&] { return stopping || next_row < row_count; });
            if (stopping) return;
            draw_pending_rows(lock);
        }
    }

    std::vector<std::thread> workers;
    std::mutex mutex;
    std::condition_variable work_available, frame_finished;
    int row_count = 0, next_row = 0, rows_remaining = 0, rows_per_batch = 0;
    bool stopping = false;
    const void* context = nullptr;
    void (*run)(const void*, int, int) = nullptr;
};
