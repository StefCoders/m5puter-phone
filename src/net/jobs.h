// Runs slow work on a background task, then hands the result to the UI loop.
#pragma once
#include <functional>

namespace jobs {
// `work` runs in the background; `done` runs later on the main loop.
void run(std::function<void()> work, std::function<void()> done = nullptr);
void deliver();      // main loop only
bool busy();
}
