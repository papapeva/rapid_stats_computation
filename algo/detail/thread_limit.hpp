#pragma once

#include <atomic>

namespace rapid_stats::detail {

inline bool try_acquire_thread(std::atomic<int>& active_threads, int max_threads) {
    /*
     * Автор: Valeriya Sokolova
     * Принимает: active_threads — сколько дополнительных потоков уже занято, max_threads — предел.
     * Возвращает: истину, если разрешение на ещё один поток получено.
     */
    int current = active_threads;

    while (current < max_threads) {
        if (active_threads.compare_exchange_weak(current, current + 1)) {
            return true;
        }
    }

    return false;
}

inline void release_thread(std::atomic<int>& active_threads) {
    /*
     * Автор: Valeriya Sokolova
     * Принимает: active_threads — счётчик занятых дополнительных потоков.
     * Возвращает: ничего; уменьшает счётчик на один.
     */
    int current = active_threads;

    while (!active_threads.compare_exchange_weak(current, current - 1)) {
    }
}

} // namespace rapid_stats::detail
