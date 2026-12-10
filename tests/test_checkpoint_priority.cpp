#include "oak_camera_control_mutex.h"
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>

int main() {
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;
    OakCameraControlMutex control;
    control.lock();
    if (control.lockCheckpointUntil(Clock::now() + 30ms, [] { return false; })) {
        std::cerr << "expired checkpoint acquired a held camera lock\n";
        return 1;
    }
    std::atomic<int> order{0}, ordinaryOrder{0}, checkpointOrder{0};
    std::atomic<bool> ordinaryStarted{false}, checkpointQueued{false};
    std::thread ordinary([&] {
        ordinaryStarted = true;
        std::lock_guard<OakCameraControlMutex> lock(control);
        ordinaryOrder = ++order;
    });
    while (!ordinaryStarted) std::this_thread::yield();
    std::thread checkpoint([&] {
        if (control.lockCheckpointUntil(Clock::now() + 1s, [&] { checkpointQueued = true; return false; })) {
            std::lock_guard<OakCameraControlMutex> lock(control, std::adopt_lock);
            checkpointOrder = ++order;
        }
    });
    while (!checkpointQueued) std::this_thread::yield();
    control.unlock();
    checkpoint.join();
    ordinary.join();
    if (checkpointOrder != 1 || ordinaryOrder != 2) {
        std::cerr << "ordinary queued operation overtook checkpoint\n";
        return 1;
    }
    if (control.lockCheckpointUntil(Clock::now() + 1s, [] { return true; })) {
        std::cerr << "disconnected checkpoint acquired the camera\n";
        return 1;
    }
    std::cout << "checkpoint priority, timeout and cancellation passed\n";
    return 0;
}
