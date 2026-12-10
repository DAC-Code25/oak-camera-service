#pragma once
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>

// Once a checkpoint is queued, ordinary photo, recording and settings
// operations cannot acquire the camera control lock ahead of it.
class OakCameraControlMutex {
  public:
    void lock() {
        std::unique_lock<std::mutex> lock(mutex_);
        ready_.wait(lock, [&] { return !locked_ && !checkpointsWaiting_; });
        locked_ = true;
    }

    bool lockCheckpointUntil(std::chrono::steady_clock::time_point deadline, const std::function<bool()> &cancelled) {
        std::unique_lock<std::mutex> lock(mutex_);
        ++checkpointsWaiting_;
        auto now = std::chrono::steady_clock::now();
        while (locked_ && now < deadline && !cancelled()) {
            ready_.wait_until(lock, std::min(deadline, now + std::chrono::milliseconds(25)));
            now = std::chrono::steady_clock::now();
        }
        const bool acquired = !locked_ && now < deadline && !cancelled();
        --checkpointsWaiting_;
        if (acquired)
            locked_ = true;
        else
            ready_.notify_all();
        return acquired;
    }

    void unlock() {
        std::lock_guard<std::mutex> lock(mutex_);
        locked_ = false;
        ready_.notify_all();
    }

  private:
    std::mutex mutex_;
    std::condition_variable ready_;
    bool locked_ = false;
    unsigned checkpointsWaiting_ = 0;
};
