#pragma once
// Bounded thread-safe queue. Producer drop-on-full (acceptable for UDP
// command traffic); consumer may block (background thread) or drain
// (main thread inside the flight loop must never block).
#include <condition_variable>
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

namespace xpmcp {

template <class T>
class BoundedQueue {
public:
    explicit BoundedQueue(size_t cap = 256) : cap_(cap) {}

    // Drops the item and returns false when full.
    bool push(T item) {
        {
            std::lock_guard<std::mutex> lk(m_);
            if (closed_) return false;
            if (q_.size() >= cap_) return false;
            q_.push_back(std::move(item));
        }
        cv_.notify_one();
        return true;
    }

    // Blocks until an item is available or the queue is closed.
    bool popWait(T& out) {
        std::unique_lock<std::mutex> lk(m_);
        cv_.wait(lk, [this] { return !q_.empty() || closed_; });
        if (q_.empty()) return false;
        out = std::move(q_.front());
        q_.pop_front();
        return true;
    }

    // Non-blocking drain; empties the queue into out.
    void drain(std::vector<T>& out) {
        std::lock_guard<std::mutex> lk(m_);
        for (auto& e : q_) out.push_back(std::move(e));
        q_.clear();
    }

    // Wakes all blocked consumers; further push() is refused.
    void close() {
        {
            std::lock_guard<std::mutex> lk(m_);
            closed_ = true;
        }
        cv_.notify_all();
    }

private:
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<T> q_;
    size_t cap_;
    bool closed_ = false;
};

} // namespace xpmcp
