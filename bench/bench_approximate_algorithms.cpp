#include "order_statistic_benchmark.hpp"
#include "range_quickselect.hpp"

#include <algorithm>
#include <iostream>
#include <iterator>
#include <vector>

namespace {

// Обёртка стандартного nth_element для получения эталонного времени.
template <typename Container>
class NthElementSelect : public rapid_stats::ExactOrderStatisticAlgorithm<Container> {
public:
    using iterator = typename rapid_stats::ExactOrderStatisticAlgorithm<Container>::iterator;

    std::vector<iterator> sort(Container& data, const std::vector<std::size_t>& ranks) override {
        /*
         * Автор: Viktor Hlyupin
         * Принимает: data — выборка, ranks — ранги от 1 до n.
         * Возвращает: итераторы статистик.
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

struct SampleCase {
    const char* name;
    std::size_t size;
    rapid_stats::SamplePattern pattern;
    std::vector<double> quantiles;
    std::size_t repeats;
};

template <typename Algorithm>
bool report(const char* name, Algorithm& algorithm,
            const rapid_stats::OrderStatisticBenchmark& benchmark, const SampleCase& sample,
            double eps) {
    /*
     * Автор: Tatiana Pechnikova
     * Принимает: name, algorithm, benchmark, sample, eps.
     * Возвращает: истину, если fail=0 и p95_err <= eps.
     */
    const auto result =
        benchmark.approximate(algorithm, sample.quantiles, eps, 0.05, 42, sample.repeats);

    const bool success = (result.failure_rate == 0.0) && (result.p95_error <= eps + 1e-9);

    std::cout << "  " << name << " eps=" << eps << "  " << result.median_ms << " мс"
              << "  p95_err=" << result.p95_error << "  fail=" << result.failure_rate;

    if (!success) {
        std::cout << "  <--- ОШИБКА: не уложились в допуск";
    }
    std::cout << "\n";
    return success;
}

bool run_case(const SampleCase& sample) {
    /*
     * Автор: Tatiana Pechnikova (адаптация кода Viktor Hlyupin)
     * Принимает: sample — вид выборки, квантили и число запусков.
     * Возвращает: истину, если для всех eps алгоритм отработал корректно.
     */
    rapid_stats::OrderStatisticBenchmark benchmark(sample.size, sample.pattern, 1);

    // Получаем эталонное время через nth_element
    NthElementSelect<rapid_stats::BenchmarkSample> baseline;
    const auto reference = benchmark.exact(baseline, sample.quantiles, sample.repeats);

    std::cout << sample.name << ", n = " << sample.size << "\n";
    std::cout << "  nth_element             " << reference.median_ms << " мс\n";

    rapid_stats::RangeQuickselect<rapid_stats::BenchmarkSample> range;

    // Проверяем для разных eps
    bool ok = true;
    ok = report("range_qs", range, benchmark, sample, 0.0) && ok;
    ok = report("range_qs", range, benchmark, sample, 0.01) && ok;
    ok = report("range_qs", range, benchmark, sample, 0.05) && ok;
    ok = report("range_qs", range, benchmark, sample, 0.10) && ok;

    std::cout << "  " << (ok ? "все проверки пройдены" : "ОБНАРУЖЕНЫ ОШИБКИ") << "\n\n";
    return ok;
}

} // namespace

int main() {
    /*
     * Автор: Tatiana Pechnikova (адаптация кода Viktor Hlyupin)
     * Принимает: ничего.
     * Возвращает: 0, если все приближенные алгоритмы уложились в допуски.
     */
    const std::vector<double> quantiles = {0, 0.01, 0.25, 0.5, 0.75, 0.99, 1};
    const SampleCase cases[] = {
        {"случайный", 100000, rapid_stats::SamplePattern::Random, quantiles, 3},
        {"по возрастанию", 20000, rapid_stats::SamplePattern::Ascending, quantiles, 1},
        {"по убыванию", 20000, rapid_stats::SamplePattern::Descending, quantiles, 1},
        {"почти отсортированный", 20000, rapid_stats::SamplePattern::AlmostSorted, quantiles, 1},
        {"много повторов", 20000, rapid_stats::SamplePattern::ManyDuplicates, quantiles, 1},
        {"все равны", 20000, rapid_stats::SamplePattern::AllEqual, quantiles, 1},
        {"два значения поровну", 20000, rapid_stats::SamplePattern::TwoValuesBalanced, quantiles,
         1},
        {"два значения, перекос", 20000, rapid_stats::SamplePattern::TwoValuesSkewed, quantiles, 1},
        {"вверх и вниз", 20000, rapid_stats::SamplePattern::UpThenDown, quantiles, 1},
        {"весь int64", 20000, rapid_stats::SamplePattern::FullInt64, quantiles, 1},
        {"общие старшие байты", 20000, rapid_stats::SamplePattern::SameHighBytes, quantiles, 1},
        {"младший байт", 20000, rapid_stats::SamplePattern::LowByteOnly, quantiles, 1},
        {"один квантиль 0.75", 20000, rapid_stats::SamplePattern::Random, {0.75}, 3},
        {"пустой запрос", 1000, rapid_stats::SamplePattern::Random, {}, 1},
    };

    bool ok = true;
    for (const SampleCase& sample : cases) {
        ok = run_case(sample) && ok;
    }
    return ok ? 0 : 1;
}
