#pragma once

#include "order_statistic_algorithm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace rapid_stats {

/*
 * MultipleRangeQuickselect: возвращает значение, чей ранг лежит в [k - h, k + h],
 * h = floor(eps * n). Ранний выход, если вся часть или блок равных опоре пересекает
 * допустимый интервал. Несколько рангов обрабатываются по возрастанию без сдвига
 * найденных позиций.
 */
template <typename Container>
class MultipleRangeQuickselect : public ApproximateOrderStatisticAlgorithm<Container> {
public:
    using Base = ApproximateOrderStatisticAlgorithm<Container>;
    using iterator = typename Base::iterator;
    using value_type = typename std::iterator_traits<iterator>::value_type;
    using difference_type = typename std::iterator_traits<iterator>::difference_type;

    static_assert(std::is_arithmetic_v<value_type> &&
                      !std::is_same_v<std::remove_cv_t<value_type>, bool>,
                  "MultipleRangeQuickselect requires an arithmetic value type");

    static_assert(std::is_base_of_v<std::random_access_iterator_tag,
                                    typename std::iterator_traits<iterator>::iterator_category>,
                  "MultipleRangeQuickselect requires random-access iterators");

    std::vector<iterator> sort_one(Container& data, std::size_t rank, double eps, double delta,
                                   std::uint64_t seed) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: data — выборка, rank — ранг от 1 до n, eps — допуск (доля n), delta — не используется, seed — зерно.
         * Возвращает: вектор из одного итератора с допустимым рангом.
         */
        return sort(data, std::vector<std::size_t>{rank}, eps, delta, seed);
    }

    std::vector<iterator> sort(Container& data, const std::vector<std::size_t>& ranks, double eps,
                               [[maybe_unused]] double delta, std::uint64_t seed) override {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: data — выборка, ranks — ранги от 1 до n, eps — допуск (доля n), delta — не используется, seed — зерно.
         * Возвращает: итераторы на допустимые ранги в порядке ranks.
         */
        partitions_ = 0;
        comparisons_ = 0;

        if (data.empty()) {
            throw std::invalid_argument("Array must not be empty");
        }
        if (!(eps >= 0.0 && eps <= 1.0)) { // отсекает и NaN
            throw std::invalid_argument("eps must be in range [0, 1]");
        }

        const std::size_t n = data.size();
        const iterator begin = std::begin(data);

        if constexpr (std::is_floating_point_v<value_type>) {
            /*
             * Автор: Tatiana Pechnikova
             * Принимает: data — контейнер.
             * Возвращает: ничего.
             */
            const iterator end = std::end(data);
            for (iterator it = begin; it != end; ++it) {
                if (!std::isfinite(*it)) {
                    throw std::invalid_argument("Array must contain only finite numbers");
                }
            }
        }

        std::vector<std::pair<std::size_t, std::size_t>> order; // (ранг с нуля, номер в запросе)
        order.reserve(ranks.size());
        for (std::size_t i = 0; i < ranks.size(); ++i) {
            if (ranks[i] == 0 || ranks[i] > n) {
                throw std::out_of_range("Rank must be in range [1, n]");
            }
            order.emplace_back(ranks[i] - 1, i);
        }
        std::sort(order.begin(), order.end());

        if (order.empty()) {
            return {};
        }

        const std::size_t h = tolerance(n, eps);
        std::mt19937_64 rng(seed);

        std::vector<iterator> result(ranks.size(), begin);
        const std::size_t last_target = order.back().first;

        // «Закреплённый» отрезок позиций [run.lt, run.gt] с одним значением, чей ранг
        // допустим. Последующие поиски его не трогают.
        bool have_run = false;
        PartitionResult run{0, 0};

        for (const auto& [target, original_index] : order) {
            // Допустимые позиции [a, b] (с нуля), без переполнения.
            const std::size_t a = h >= target ? 0 : target - h;
            const std::size_t b = (n - 1 - target) <= h ? n - 1 : target + h;

            // Ранги идут по возрастанию, поэтому прежний отрезок мог уже подойти.
            if (!(have_run && run.lt <= b && a <= run.gt)) {
                const std::size_t lo = have_run ? run.gt + 1 : 0;
                run = select_run(begin, lo, n - 1, a, b, rng, target != last_target);
                have_run = true;
            }
            // Позиция внутри отрезка и внутри [a, b]: и значение, и позиция допустимы.
            result[original_index] = begin + static_cast<difference_type>(std::max(run.lt, a));
        }
        return result;
    }

    [[nodiscard]] std::uint64_t partitions() const noexcept {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: ничего.
         * Возвращает: число разбиений за последний вызов sort().
         */
        return partitions_;
    }

    [[nodiscard]] std::uint64_t comparisons() const noexcept {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: ничего.
         * Возвращает: число сравнений значений за последний вызов sort().
         */
        return comparisons_;
    }

private:
    struct PartitionResult {
        std::size_t lt;
        std::size_t gt;
    };

    std::uint64_t partitions_ = 0;
    std::uint64_t comparisons_ = 0;

    static value_type& at(iterator first, std::size_t i) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: first — начало массива, i — индекс.
         * Возвращает: ссылку на элемент.
         */
        return first[static_cast<difference_type>(i)];
    }

    static std::size_t tolerance(std::size_t n, double eps) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: n — размер массива, eps — допуск от 0 до 1.
         * Возвращает: целый допуск h = floor(eps * n), не больше n. Округление вниз не позволяет превысить заданную долю eps.
         */
        const double scaled = std::floor(eps * static_cast<double>(n));
        if (scaled >= static_cast<double>(n)) {
            return n;
        }
        return static_cast<std::size_t>(scaled);
    }

    static std::size_t random_index(std::size_t lo, std::size_t hi, std::mt19937_64& rng) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: lo и hi — границы диапазона включительно, rng — генератор.
         * Возвращает: равномерно выбранный индекс из [lo, hi]. Отбраковка вместо std::uniform_int_distribution делает результат одинаковым на любой платформе.
         */
        const std::uint64_t span = static_cast<std::uint64_t>(hi - lo) + 1;
        if (span == 0) {
            return lo + static_cast<std::size_t>(rng());
        }
        const std::uint64_t threshold = (std::uint64_t{0} - span) % span;
        while (true) {
            const std::uint64_t x = rng();
            if (x >= threshold) {
                return lo + static_cast<std::size_t>(x % span);
            }
        }
    }

    PartitionResult partition3(iterator first, std::size_t lo, std::size_t hi,
                               const value_type& pivot) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: first — начало массива, lo, hi — границы, pivot — опорное значение из A[lo..hi].
         * Возвращает: границы блока элементов, равных pivot.
         */
        std::size_t lt = lo;
        std::size_t i = lo;
        std::size_t gt = hi;
        std::uint64_t c = 0;

        while (i <= gt) {
            ++c;
            if (at(first, i) < pivot) {
                std::swap(at(first, lt), at(first, i));
                ++lt;
                ++i;
            } else {
                ++c;
                if (at(first, i) > pivot) {
                    // gt не уходит ниже lo: сам элемент-опора остаётся в [lt, gt].
                    std::swap(at(first, i), at(first, gt));
                    --gt;
                } else {
                    ++i;
                }
            }
        }
        comparisons_ += c;
        return {lt, gt};
    }

    PartitionResult select_run(iterator first, std::size_t lo, std::size_t hi, std::size_t a,
                               std::size_t b, std::mt19937_64& rng, bool more_ranks) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: first — начало массива, lo, hi — границы; a, b — допустимые позиции (a <= b); rng — генератор; more_ranks — будут ли ещё запросы после этого.
         * Возвращает: отрезок позиций с допустимым значением, пересекающийся с [a, b].
         */
        while (true) {
            // Вся оставшаяся часть допустима: подходит любой её элемент.
            if (a <= lo && hi <= b) {
                if (more_ranks && lo < hi) {
                    // Первый элемент должен стать точным минимумом части, иначе
                    // следующие поиски (правее lo) потеряли бы порядок относительно него.
                    auto begin_it = first + static_cast<difference_type>(lo);
                    auto end_it = first + static_cast<difference_type>(hi) + 1;
                    std::iter_swap(begin_it, std::min_element(begin_it, end_it));
                    comparisons_ += hi - lo;
                }
                return {lo, lo};
            }

            const std::size_t pivot_index = random_index(lo, hi, rng);
            const value_type pivot = at(first, pivot_index);

            const PartitionResult part = partition3(first, lo, hi, pivot);
            ++partitions_;

            // Блок равных опоре пересекает [a, b]: возвращаем опорное значение.
            if (part.lt <= b && a <= part.gt) {
                return part;
            }

            if (part.gt < a) {
                lo = part.gt + 1;
            } else {
                hi = part.lt - 1;
            }
        }
    }
};

} // namespace rapid_stats
