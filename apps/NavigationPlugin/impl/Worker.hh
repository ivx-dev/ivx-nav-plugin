// Answers one kind of question on a thread of its own, one at a time; of several asked, the last alone counts.
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace system_navigation {

template <class Question, class Answer> class Worker {
public:
    using GivenUp = std::function<bool()>;           // true: the answer is not wanted any more
    // Both are called on its thread. `ready`: an answer waits in take().
    Worker(std::function<Answer(const Question&, const GivenUp&)> work, std::function<void()> ready)
        : m_work(std::move(work)), m_ready(std::move(ready)), m_thread([this] { run(); }) {}
    ~Worker() {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
            m_wanted = 0;
        }
        m_wake.notify_one();
        m_thread.join();
    }
    void ask(uint32_t ticket, Question question) {   // a ticket is not 0
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_asked.emplace(ticket, std::move(question));
            m_wanted = ticket;
            m_done.reset();
        }
        m_wake.notify_one();
    }
    void forget() {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_asked.reset();
        m_done.reset();
        m_wanted = 0;
    }
    // Until an answer waits in take(), this long at the most; `ready` comes all the same.
    bool await(std::chrono::milliseconds most) {
        std::unique_lock<std::mutex> lock(m_mutex);
        return m_answered.wait_for(lock, most, [this] { return m_done.has_value(); });
    }
    std::optional<std::pair<uint32_t, Answer>> take() {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return std::exchange(m_done, std::nullopt);
    }

private:
    bool givenUp(uint32_t ticket) {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_wanted != ticket;
    }
    void run() {
        std::unique_lock<std::mutex> lock(m_mutex);
        while (true) {
            m_wake.wait(lock, [this] { return m_stop || m_asked; });
            if (m_stop) return;
            const auto asked = *std::exchange(m_asked, std::nullopt);
            lock.unlock();
            Answer answer = m_work(asked.second, [&] { return givenUp(asked.first); });
            lock.lock();
            if (m_wanted != asked.first) continue;
            m_done.emplace(asked.first, std::move(answer));
            lock.unlock();
            m_answered.notify_all();
            m_ready();
            lock.lock();
        }
    }
    const std::function<Answer(const Question&, const GivenUp&)> m_work;
    const std::function<void()> m_ready;
    std::mutex m_mutex;
    std::condition_variable m_wake, m_answered;
    std::optional<std::pair<uint32_t, Question>> m_asked;
    std::optional<std::pair<uint32_t, Answer>> m_done;
    uint32_t m_wanted = 0;                           // the ticket whose answer is wanted; 0: none
    bool m_stop = false;
    std::thread m_thread;                            // the last: it uses all of them
};

}  // namespace system_navigation
