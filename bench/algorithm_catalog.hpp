#pragma once

// Запуск одного алгоритма по короткому имени на уже готовом массиве int64.

#include "approx_median.hpp"
#include "bfprt.hpp"
#include "floyd_rivest.hpp"
#include "multiple_quickselect.hpp"
#include "multiple_range_quickselect.hpp"
#include "order_statistic_benchmark.hpp"
#include "partial_quicksort.hpp"
#include "quickselect_adaptive.hpp"
#include "radix_select.hpp"
#include "random_sampling.hpp"
#include "range_quickselect.hpp"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace rapid_stats {

namespace detail {

template <typename Container>
class NthElementSelect : public ExactOrderStatisticAlgorithm<Container> {
public:
    using iterator = typename ExactOrderStatisticAlgorithm<Container>::iterator;

    std::vector<iterator> sort(Container& data, const std::vector<std::size_t>& ranks) override {
        /*
         * Автор: Viktor Hlyupin
         * Принимает: data — выборка, ranks — ранги от 1 до n.
         * Возвращает: итераторы статистик. Уже выбранные позиции дальше не двигаются.
         */
        std::vector<std::size_t> order = ranks;
        std::sort(order.begin(), order.end());
        order.erase(std::unique(order.begin(), order.end()), order.end());

        auto from = std::begin(data);
        for (const std::size_t rank : order) {
            auto nth = std::begin(data) + static_cast<std::ptrdiff_t>(rank - 1);
            std::nth_element(from, nth, std::end(data));
            from = std::next(nth);
        }

        std::vector<iterator> result;
        result.reserve(ranks.size());
        for (const std::size_t rank : ranks) {
            result.push_back(std::begin(data) + static_cast<std::ptrdiff_t>(rank - 1));
        }
        return result;
    }
};

template <typename Container>
class MultipleQuickselectExact : public ExactOrderStatisticAlgorithm<Container> {
public:
    using iterator = typename ExactOrderStatisticAlgorithm<Container>::iterator;
    using value_type = typename std::iterator_traits<iterator>::value_type;

    std::vector<iterator> sort(Container& data, const std::vector<std::size_t>& ranks) override {
        /*
         * Автор: Viktor Hlyupin
         * Принимает: data — выборка, ranks — ранги от 1 до n.
         * Возвращает: итераторы на значения Multiple Quickselect.
         */
        MultipleQuickselectAlgorithm<Container> algorithm;
        const std::vector<value_type> values = algorithm.sort(data, ranks, 1);
        std::vector<iterator> result;
        result.reserve(values.size());
        const auto end = std::end(data);
        for (const value_type value : values) {
            const auto found = std::find(std::begin(data), end, value);
            if (found == end) {
                throw std::logic_error("Multiple quickselect value is missing");
            }
            result.push_back(found);
        }
        return result;
    }
};

inline void require_known(std::string_view name) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — имя, которого нет в каталоге.
     * Возвращает: ничего. Бросает invalid_argument.
     */
    throw std::invalid_argument("Unknown algorithm: " + std::string(name));
}

} // namespace detail

inline BenchResult run_exact(std::string_view name, const BenchmarkSample& data,
                             const std::vector<double>& quantiles, std::size_t repeats) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — алгоритм, data — выборка, quantiles — доли, repeats — число запусков.
     * Возвращает: медиану времени и ответы последнего запуска.
     */
    OrderStatisticBenchmark benchmark(data);
    if (name == "bfprt") {
        BfprtAlgorithm<BenchmarkSample> algorithm;
        return benchmark.exact(algorithm, quantiles, repeats);
    }
    if (name == "radix") {
        RadixSelectAlgorithm<BenchmarkSample> algorithm;
        return benchmark.exact(algorithm, quantiles, repeats);
    }
    if (name == "partial") {
        PartialQuicksortAlgorithm<BenchmarkSample> algorithm;
        return benchmark.exact(algorithm, quantiles, repeats);
    }
    if (name == "adaptive") {
        QuickselectAdaptive<BenchmarkSample> algorithm;
        return benchmark.exact(algorithm, quantiles, repeats);
    }
    if (name == "floyd") {
        FloydRivestSelect<BenchmarkSample> algorithm;
        return benchmark.exact(algorithm, quantiles, repeats);
    }
    if (name == "multiple") {
        detail::MultipleQuickselectExact<BenchmarkSample> algorithm;
        return benchmark.exact(algorithm, quantiles, repeats);
    }
    if (name == "nth") {
        detail::NthElementSelect<BenchmarkSample> algorithm;
        return benchmark.exact(algorithm, quantiles, repeats);
    }
    detail::require_known(name);
    return {};
}

inline BenchResult run_approximate(std::string_view name, const BenchmarkSample& data,
                                   const std::vector<double>& quantiles, double eps, double delta,
                                   std::uint64_t seed, std::size_t repeats) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — алгоритм, data — выборка, quantiles — доли, eps и delta — допуск, seed — первое зерно, repeats — число запусков.
     * Возвращает: медиану времени, ошибку ранга и долю неудачных запусков.
     */
    OrderStatisticBenchmark benchmark(data);
    if (name == "multiple_range") {
        MultipleRangeQuickselect<BenchmarkSample> algorithm;
        return benchmark.approximate(algorithm, quantiles, eps, delta, seed, repeats);
    }
    if (name == "range") {
        RangeQuickselect<BenchmarkSample> algorithm;
        return benchmark.approximate(algorithm, quantiles, eps, delta, seed, repeats);
    }
    if (name == "sampling") {
        RandomSamplingAlgorithm<BenchmarkSample> algorithm;
        return benchmark.approximate(algorithm, quantiles, eps, delta, seed, repeats);
    }
    if (name == "approx_median") {
        ApproxMedianAlgorithm<BenchmarkSample> algorithm;
        return benchmark.approximate(algorithm, quantiles, eps, delta, seed, repeats);
    }
    detail::require_known(name);
    return {};
}

} // namespace rapid_stats
