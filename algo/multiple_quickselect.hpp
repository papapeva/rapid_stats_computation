#pragma once

#include "order_statistic_algorithm.hpp"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <mutex>
#include <optional>
#include <queue>
#include <random>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace rapid_stats {

// Точный поиск нескольких порядковых статистик за один запуск.
// Массив может переставляться. Для поиска используется случайный опорный элемент.
template <typename Container>
class MultipleQuickselectAlgorithm : public OrderStatisticAlgorithm<Container> {
public:
    using iterator = typename OrderStatisticAlgorithm<Container>::iterator;
    using value_type = typename std::iterator_traits<iterator>::value_type;
    using difference_type = typename std::iterator_traits<iterator>::difference_type;

    std::vector<value_type> sort(Container& data, const std::vector<std::size_t>& ranks,
                                 std::uint64_t seed) {
        /*
         * Автор: Valeriya Sokolova
         * Принимает: data — выборка, ranks — ранги от 1 до n, seed — зерно генератора.
         * Возвращает: значения порядковых статистик в порядке ranks.
         */
        const auto distance = std::distance(std::begin(data), std::end(data));

        if (distance < 0) {
            throw std::invalid_argument("Invalid iterator range");
        }

        const std::size_t n = static_cast<std::size_t>(distance);

        if (n == 0) {
            throw std::invalid_argument("Array must not be empty");
        }

        if (ranks.empty()) {
            throw std::invalid_argument("Ranks must not be empty");
        }

        for (const std::size_t rank : ranks) {
            if (rank < 1 || rank > n) {
                throw std::out_of_range("Rank must be in [1, n]");
            }
        }

        if constexpr (std::is_same_v<std::remove_cv_t<value_type>, double>) {
            /*
             * Автор: Valeriya Sokolova
             * Принимает: ветвь для типа double.
             * Возвращает: ничего; неконечные значения отклоняются до перестановок.
             */
            for (auto it = std::begin(data); it != std::end(data); ++it) {
                if (!std::isfinite(*it)) {
                    throw std::invalid_argument("Array must contain only finite double values");
                }
            }
        }

        // Список запросов: ранг и найденное значение.
        struct Query {
            std::size_t rank;
            std::optional<value_type> value;
        };

        std::vector<Query> queries;
        queries.reserve(ranks.size());

        for (const std::size_t rank : ranks) {
            queries.push_back({rank, std::nullopt});
        }

        // Сортируем запросы по возрастанию ранга.
        std::sort(queries.begin(), queries.end(), [](const Query& lhs, const Query& rhs) {
            /*
             * Автор: Valeriya Sokolova
             * Принимает: lhs и rhs — запросы с рангами.
             * Возвращает: истину, если ранг lhs меньше ранга rhs.
             */
            return lhs.rank < rhs.rank;
        });

        // Генератор создаётся один раз на весь запуск.
        std::mt19937_64 rng(seed);

        // Начальная задача помещается в явный стек.
        // Начальная задача помещается в очередь.
        struct Frame {
            std::size_t lo;
            std::size_t hi;
            std::size_t begin;
            std::size_t end;
            std::uint64_t seed;
        };

        std::queue<Frame> tasks;
        tasks.push({0, n - 1, 0, queries.size(), seed});

        const iterator first = std::begin(data);

        std::mutex mutex;
        std::condition_variable cv;

        std::size_t outstanding = 1;
        bool stop = false;
        std::exception_ptr worker_error;

        // Обработка одной задачи.
        auto process_task = [&](const Frame& frame) {
            /*
             * Автор: Valeriya Sokolova
             * Принимает: frame — границы отрезка и запросов.
             * Возвращает: дочерние задачи для левой и правой частей.
             */
            const std::size_t lo = frame.lo;
            const std::size_t hi = frame.hi;
            const std::size_t b = frame.begin;
            const std::size_t e = frame.end;

            std::vector<Frame> children;

            if (b == e) {
                return children;
            }

            // Если остался один элемент, он соответствует всем запросам.
            if (lo == hi) {
                for (std::size_t j = b; j < e; ++j) {
                    queries[j].value = *(first + static_cast<difference_type>(lo));
                }

                return children;
            }

            // Генератор создаётся отдельно для каждой задачи.
            std::mt19937_64 rng(frame.seed);

            // Случайно выбираем опорный элемент.
            const std::size_t pivot_index = random_index(rng, lo, hi);
            const value_type pivot = *(first + static_cast<difference_type>(pivot_index));

            // Разбиваем текущую часть на три группы.
            const auto [lt, gt] = partition3(first, lo, hi, pivot);

            // Определяем запросы, попавшие в группу равных элементов.
            const auto u_it = std::lower_bound(queries.begin() + static_cast<std::ptrdiff_t>(b),
                                               queries.begin() + static_cast<std::ptrdiff_t>(e),
                                               lt + 1, [](const Query& query, std::size_t rank) {
                                                   /*
                                                    * Автор: Valeriya Sokolova
                                                    * Принимает: query — запрос и rank — граница.
                                                    * Возвращает: истину, если ранг запроса меньше границы.
                                                    */
                                                   return query.rank < rank;
                                               });

            const auto v_it = std::upper_bound(queries.begin() + static_cast<std::ptrdiff_t>(b),
                                               queries.begin() + static_cast<std::ptrdiff_t>(e),
                                               gt + 1, [](std::size_t rank, const Query& query) {
                                                   /*
                                                    * Автор: Valeriya Sokolova
                                                    * Принимает: rank — граница и query — запрос.
                                                    * Возвращает: истину, если граница меньше ранга запроса.
                                                    */
                                                   return rank < query.rank;
                                               });

            const std::size_t u = static_cast<std::size_t>(u_it - queries.begin());
            const std::size_t v = static_cast<std::size_t>(v_it - queries.begin());

            // Все ранги из равной части уже найдены.
            for (std::size_t j = u; j < v; ++j) {
                queries[j].value = pivot;
            }

            // Для каждой дочерней задачи создаём отдельное зерно генератора.
            const std::uint64_t left_seed = rng();
            const std::uint64_t right_seed = rng();

            // Правую часть помещаем первой.
            if (v < e) {
                children.push_back({gt + 1, hi, v, e, right_seed});
            }

            if (b < u) {
                children.push_back({lo, lt - 1, b, u, left_seed});
            }

            return children;
        };

        // Функция, выполняемая каждым потоком.
        auto worker = [&]() {
            /*
             * Автор: Valeriya Sokolova
             * Принимает: очередь задач, захваченную этим потоком.
             * Возвращает: ничего; обрабатывает задачи, пока очередь не опустеет.
             */
            try {
                while (true) {
                    Frame frame;

                    {
                        std::unique_lock<std::mutex> lock(mutex);

                        cv.wait(lock, [&]() {
                            /*
                             * Автор: Valeriya Sokolova
                             * Принимает: флаги остановки и состояние очереди.
                             * Возвращает: истину, когда потоку можно забрать задачу или выйти.
                             */
                            return stop || !tasks.empty() || outstanding == 0;
                        });

                        if (stop || outstanding == 0) {
                            return;
                        }

                        frame = tasks.front();
                        tasks.pop();
                    }

                    // Обрабатываем задачу без блокировки очереди.
                    auto children = process_task(frame);

                    {
                        std::lock_guard<std::mutex> lock(mutex);

                        if (stop) {
                            return;
                        }

                        for (const Frame& child : children) {
                            tasks.push(child);
                        }

                        outstanding += children.size();
                        --outstanding;
                    }

                    cv.notify_all();
                }
            } catch (...) {
                {
                    std::lock_guard<std::mutex> lock(mutex);

                    if (!worker_error) {
                        worker_error = std::current_exception();
                    }

                    stop = true;
                }

                cv.notify_all();
            }
        };

        // Основной поток + максимум три дополнительных.
        const std::size_t extra_threads = ranks.size() > 1 ? 3 : 0;

        std::vector<std::thread> workers;
        workers.reserve(extra_threads);

        try {
            for (std::size_t i = 0; i < extra_threads; ++i) {
                workers.emplace_back(worker);
            }
        } catch (...) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                stop = true;
            }

            cv.notify_all();

            for (auto& thread : workers) {
                if (thread.joinable()) {
                    thread.join();
                }
            }

            throw;
        }

        // Основной поток тоже обрабатывает задачи.
        worker();

        // Дожидаемся завершения дополнительных потоков.
        for (auto& thread : workers) {
            if (thread.joinable()) {
                thread.join();
            }
        }

        if (worker_error) {
            std::rethrow_exception(worker_error);
        }

        // Восстанавливаем результаты в исходном порядке ranks.
        std::vector<value_type> result;
        result.reserve(ranks.size());

        for (const std::size_t rank : ranks) {
            const auto it = std::lower_bound(queries.begin(), queries.end(), rank,
                                             [](const Query& query, std::size_t value) {
                                                 /*
                    * Автор: Valeriya Sokolova
                    * Принимает: query — запрос и value — искомый ранг.
                    * Возвращает: истину, если ранг запроса меньше искомого.
                    */
                                                 return query.rank < value;
                                             });

            if (it == queries.end() || it->rank != rank || !it->value) {
                throw std::logic_error("Failed to find requested order statistic");
            }

            result.push_back(*it->value);
        }

        return result;
    }

private:
    // Равномерный случайный выбор индекса из [lo, hi].
    static std::size_t random_index(std::mt19937_64& rng, std::size_t lo, std::size_t hi) {
        /*
         * Автор: Valeriya Sokolova
         * Принимает: rng — генератор, lo и hi — границы диапазона включительно.
         * Возвращает: случайный индекс из [lo, hi].
         */
        std::uniform_int_distribution<std::size_t> distribution(lo, hi);
        return distribution(rng);
    }

    // Трёхчастное разбиение вокруг опорного значения.
    // [lo, lt) — меньше pivot.
    // [lt, gt] — равно pivot.
    // (gt, hi] — больше pivot.
    static std::pair<std::size_t, std::size_t> partition3(iterator first, std::size_t lo,
                                                          std::size_t hi, const value_type& pivot) {
        /*
         * Автор: Valeriya Sokolova
         * Принимает: first — начало массива, lo и hi — границы, pivot — опора.
         * Возвращает: границы группы элементов, равных опоре.
         */

        // Используем знаковый тип для безопасного уменьшения gt.
        difference_type lt = static_cast<difference_type>(lo);
        difference_type i = static_cast<difference_type>(lo);
        difference_type gt = static_cast<difference_type>(hi);

        while (i <= gt) {
            if (*(first + i) < pivot) {
                std::iter_swap(first + lt, first + i);
                ++lt;
                ++i;
            } else if (pivot < *(first + i)) {
                std::iter_swap(first + i, first + gt);
                --gt;
            } else {
                ++i;
            }
        }

        return {static_cast<std::size_t>(lt), static_cast<std::size_t>(gt)};
    }
};

} // namespace rapid_stats
