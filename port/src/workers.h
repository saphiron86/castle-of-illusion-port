// A small pool of worker threads for the CPU line renderer (docs/notes/native-renderer.md,
// "Optimise the CPU line renderer"): jobs are posted one at a time (a line as it is reached)
// and taken by whichever worker is free; wait() returns once every posted job is done.
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class Workers {
public:
    // run(job, worker): worker is 0 to count() - 1, so each can keep state of its own.
    using Run = std::function<void(int job, int worker)>;

    Workers() = default;
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;
    ~Workers() { stop(); }

    // Starts `count` threads (none: 0); a running pool is stopped first.
    void start(int count)
    {
        stop();
        quit = false;
        for (int i = 0; i < count; i++)
            threads.emplace_back([this, i] { loop(i); });
    }
    void stop()
    {
        if (threads.empty())
            return;
        {
            std::lock_guard<std::mutex> lock(mutex);
            quit = true;
        }
        wake.notify_all();
        for (std::thread& t : threads)
            t.join();
        threads.clear();
    }
    int count() const { return (int)threads.size(); }

    // A batch: begin(run) once, then post() jobs 0, 1, 2 ... (each runs once, in any order,
    // perhaps at once), then wait(). run must stay valid until wait() returns.
    void begin(Run run_)
    {
        run = std::move(run_);
        posted = 0;
        taken = 0;
        done.store(0);
    }
    void post()
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            posted++;
        }
        wake.notify_one();
    }
    // Waits for every posted job, running some on this thread meanwhile.
    void wait()
    {
        for (;;) {
            int job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                if (taken == posted)
                    break;
                job = taken++;
            }
            run(job, (int)threads.size());          // (this thread: the last worker number)
            done.fetch_add(1);
        }
        std::unique_lock<std::mutex> lock(mutex);
        finished.wait(lock, [this] { return done.load() == posted; });
    }

private:
    void loop(int worker)
    {
        for (;;) {
            int job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this] { return quit || taken < posted; });
                if (quit)
                    return;
                job = taken++;
            }
            run(job, worker);
            if (done.fetch_add(1) + 1 >= posted_now()) {
                std::lock_guard<std::mutex> lock(mutex);   // (so wait() can't miss it)
                finished.notify_all();
            }
        }
    }
    int posted_now()
    {
        std::lock_guard<std::mutex> lock(mutex);
        return posted;
    }

    std::vector<std::thread> threads;
    std::mutex mutex;
    std::condition_variable wake, finished;
    bool quit = false;
    Run run;
    int posted = 0, taken = 0;                      // (under mutex)
    std::atomic<int> done{0};
};
