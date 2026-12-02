#pragma once

#include "order_statistic_algorithm.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace rapid_stats {

/*
 * RangeQuickselect: для каждого ранга отдельно возвращает значение из окна [k - h, k + h],
 * h = floor(eps * n). Случайная опора. Ранний выход, если весь отрезок или блок равных
 * опоре пересекает допустимый интервал.
 */
template <typename Container>
class RangeQuickselect : public ApproximateOrderStatisticAlgorithm<Container> {
public:
    using Base = ApproximateOrderStatisticAlgorithm<Container>;
    using iterator = typename Base::iterator;
    using value_type = typename std::iterator_traits<iterator>::value_type;

    static_assert(std::is_arithmetic_v<value_type> &&
                      !std::is_same_v<std::remove_cv_t<value_type>, bool>,
                  "RangeQuickselect requires an arithmetic value type");

    static_assert(std::is_base_of_v<std::random_access_iterator_tag,
                                    typename std::iterator_traits<iterator>::iterator_category>,
                  "RangeQuickselect requires random-access iterators");

    std::vector<iterator> sort(Container& data, const std::vector<std::size_t>& ranks, double eps,
                               [[maybe_unused]] double delta, std::uint64_t seed) override {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: data — выборка, ranks — ранги от 1 до n, eps — допуск (доля n), delta — не используется, seed — зерно.
         * Возвращает: итераторы допустимых рангов. Каждый ранг ищется отдельным проходом.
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
        auto begin = std::begin(data);
        auto end = std::end(data);

        if constexpr (std::is_floating_point_v<value_type>) {
            /*
             * Автор: Tatiana Pechnikova
             * Принимает: data — контейнер.
             * Возвращает: ничего.
             */
            for (auto it = begin; it != end; ++it) {
                if (!std::isfinite(*it)) {
                    throw std::invalid_argument("Array must contain only finite numbers");
                }
            }
        }

        if (ranks.empty()) {
            return {};
        }

        for (const std::size_t rank : ranks) {
            if (rank == 0 || rank > n) {
                throw std::out_of_range("Rank must be in range [1, n]");
            }
        }

        const std::size_t h = tolerance(n, eps);
        std::mt19937_64 rng(seed);
        // Значения снимаются копией: следующий ранг снова переставляет массив.
        std::vector<value_type> values;
        values.reserve(ranks.size());
        for (const std::size_t rank : ranks) {
            values.push_back(select_value(data, rank - 1, n, h, rng));
        }
        std::vector<iterator> result;
        result.reserve(values.size());
        for (const value_type& result_value : values) {
            result.push_back(find_value_iterator(data, result_value));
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
         * Возвращает: число сравнений с опорным элементом за последний вызов sort().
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

    iterator find_value_iterator(Container& data, const value_type& value) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: data — контейнер, value — искомое значение.
         * Возвращает: итератор на первое вхождение value в data.
         */
        auto it = std::begin(data);
        while (it != std::end(data) && *it != value) {
            ++it;
        }
        if (it == std::end(data)) {
            throw std::logic_error("Selected value was not found");
        }
        return it;
    }

    std::size_t random_index(std::size_t lo, std::size_t hi, std::mt19937_64& rng) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: lo и hi — границы диапазона включительно, rng — генератор.
         * Возвращает: случайный индекс из [lo, hi].
         */
        std::uniform_int_distribution<std::size_t> dist(lo, hi);
        return dist(rng);
    }

    PartitionResult partition3(Container& data, std::size_t lo, std::size_t hi,
                               const value_type& pivot) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: data, lo, hi — границы диапазона, pivot — опорное значение.
         * Возвращает: границы блока элементов, равных pivot.
         */
        auto begin = std::begin(data);
        std::size_t lt = lo;
        std::size_t i = lo;
        std::size_t gt = hi;

        while (i <= gt) {
            ++comparisons_;
            if (*(begin + static_cast<std::ptrdiff_t>(i)) < pivot) {
                std::iter_swap(begin + static_cast<std::ptrdiff_t>(lt),
                               begin + static_cast<std::ptrdiff_t>(i));
                ++lt;
                ++i;
            } else {
                ++comparisons_;
                if (*(begin + static_cast<std::ptrdiff_t>(i)) > pivot) {
                    std::iter_swap(begin + static_cast<std::ptrdiff_t>(i),
                                   begin + static_cast<std::ptrdiff_t>(gt));
                    --gt;
                } else {
                    ++i;
                }
            }
        }
        return {lt, gt};
    }

    value_type select_value(Container& data, std::size_t target_rank, std::size_t n, std::size_t h,
                            std::mt19937_64& rng) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: data, target_rank, n, h, rng — параметры и генератор.
         * Возвращает: значение, ранг которого входит в допустимый интервал [target_rank - h, target_rank + h].
         */
        auto begin = std::begin(data);

        const std::size_t a = h >= target_rank ? 0 : target_rank - h;
        const std::size_t distance_to_end = n - 1 - target_rank;
        const std::size_t b = h >= distance_to_end ? n - 1 : target_rank + h;

        std::size_t lo = 0;
        std::size_t hi = n - 1;

        while (true) {
            // Все ранги текущего диапазона входят в [a, b].
            if (a <= lo && hi <= b) {
                return *(begin + static_cast<std::ptrdiff_t>(lo));
            }

            const auto pivot_index = random_index(lo, hi, rng);
            const value_type pivot = *(begin + static_cast<std::ptrdiff_t>(pivot_index));

            const auto part = partition3(data, lo, hi, pivot);
            ++partitions_;

            // Блок равных pivot имеет нулевые ранги [lt, gt].
            if (part.lt <= b && a <= part.gt) {
                return *(begin + static_cast<std::ptrdiff_t>(part.lt));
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
