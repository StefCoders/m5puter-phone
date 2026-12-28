#include "jobs.h"
#include <deque>
#include <mutex>
#ifdef ESP_PLATFORM
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace jobs {
struct Job { std::function<void()> work, done; };
static std::mutex mx;
static std::deque<Job> todo, finished;
static bool running = false;

static void drain() {
    while (true) {
        Job j;
        {
            std::lock_guard<std::mutex> l(mx);
            if (todo.empty()) { running = false; return; }
            j = std::move(todo.front());
            todo.pop_front();
        }
        j.work();
        j.work = nullptr;                 // release captures before the UI sees the result
        std::lock_guard<std::mutex> l(mx);
        finished.push_back(std::move(j));
    }
}
#ifdef ESP_PLATFORM
static void task(void*) { drain(); vTaskDelete(nullptr); }
#endif
void run(std::function<void()> work, std::function<void()> done) {
    bool start;
    {
        std::lock_guard<std::mutex> l(mx);
        todo.push_back({std::move(work), std::move(done)});
        start = !running;
        running = true;
    }
    if (!start) return;
#ifdef ESP_PLATFORM
    // The task only exists while there is work, so its stack is not kept around.
    if (xTaskCreatePinnedToCore(task, "jobs", 10240, nullptr, 1, nullptr, 0) != pdPASS) {
        std::lock_guard<std::mutex> l(mx);
        running = false;                  // retried by deliver()
    }
#else
    drain();
#endif
}
void deliver() {
    while (true) {
        Job j;
        bool restart = false;
        {
            std::lock_guard<std::mutex> l(mx);
            if (!finished.empty()) { j = std::move(finished.front()); finished.pop_front(); }
            else if (!running && !todo.empty()) { restart = true; }
            else return;
        }
        if (restart) { run([] {}); return; }
        if (j.done) j.done();
    }
}
bool busy() { std::lock_guard<std::mutex> l(mx); return running || !finished.empty(); }
}
