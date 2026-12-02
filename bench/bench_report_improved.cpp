#include "algorithm_catalog.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

struct Algo {
    const char* name;
    const char* color;
};

struct Options {
    std::string pattern = "random";
    std::size_t size = 100000;
    double eps = 0.05;
    double delta = 0.05;
    std::uint64_t seed = 1;
    std::size_t repeats = 5;
};

const Algo kExact[] = {
    {"bfprt", "#3b6ea5"}, {"radix", "#d97706"},    {"partial", "#2f7d4a"}, {"adaptive", "#9b3a4a"},
    {"floyd", "#6b5b95"}, {"multiple", "#1f7a8c"}, {"nth", "#8a8f98"},
};

const Algo kApprox[] = {
    {"range", "#3b6ea5"},
    {"sampling", "#d97706"},
    {"approx_median", "#2f7d4a"},
};

const rapid_stats::SamplePattern kPatterns[] = {
    rapid_stats::SamplePattern::Random,
    rapid_stats::SamplePattern::Ascending,
    rapid_stats::SamplePattern::Descending,
    rapid_stats::SamplePattern::AlmostSorted,
    rapid_stats::SamplePattern::ManyDuplicates,
    rapid_stats::SamplePattern::AllEqual,
    rapid_stats::SamplePattern::TwoValuesBalanced,
    rapid_stats::SamplePattern::TwoValuesSkewed,
    rapid_stats::SamplePattern::UpThenDown,
    rapid_stats::SamplePattern::FullInt64,
    rapid_stats::SamplePattern::SameHighBytes,
    rapid_stats::SamplePattern::LowByteOnly,
};

const std::size_t kSizes[] = {1000000, 5000000, 10000000, 100000000};
const std::size_t kRepeats = 5;
const std::size_t kBoxRuns = 50;
const std::size_t kBoxSize = 10000;
const double kEps = 0.05;
const double kDelta = 0.05;
const std::uint64_t kSeed = 1;

std::vector<double> quantiles() {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: ничего.
     * Возвращает: доли Яны от минимума до максимума.
     */
    return {0.25};
}

bool is_exact(std::string_view name) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — короткое имя алгоритма.
     * Возвращает: истину, если это точный алгоритм каталога.
     */
    for (const Algo& algo : kExact) {
        if (name == algo.name) {
            return true;
        }
    }
    return false;
}

bool is_approximate(std::string_view name) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — короткое имя алгоритма.
     * Возвращает: истину, если это приближённый алгоритм каталога.
     */
    for (const Algo& algo : kApprox) {
        if (name == algo.name) {
            return true;
        }
    }
    return false;
}

rapid_stats::SamplePattern parse_pattern(std::string_view text) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: text — английское имя вида выборки.
     * Возвращает: SamplePattern. Неизвестное имя — invalid_argument.
     */
    if (text == "random") {
        return rapid_stats::SamplePattern::Random;
    }
    if (text == "ascending") {
        return rapid_stats::SamplePattern::Ascending;
    }
    if (text == "descending") {
        return rapid_stats::SamplePattern::Descending;
    }
    if (text == "almost_sorted") {
        return rapid_stats::SamplePattern::AlmostSorted;
    }
    if (text == "many_duplicates") {
        return rapid_stats::SamplePattern::ManyDuplicates;
    }
    if (text == "all_equal") {
        return rapid_stats::SamplePattern::AllEqual;
    }
    if (text == "two_balanced") {
        return rapid_stats::SamplePattern::TwoValuesBalanced;
    }
    if (text == "two_skewed") {
        return rapid_stats::SamplePattern::TwoValuesSkewed;
    }
    if (text == "up_then_down") {
        return rapid_stats::SamplePattern::UpThenDown;
    }
    if (text == "full_int64") {
        return rapid_stats::SamplePattern::FullInt64;
    }
    if (text == "same_high_bytes") {
        return rapid_stats::SamplePattern::SameHighBytes;
    }
    if (text == "low_byte_only") {
        return rapid_stats::SamplePattern::LowByteOnly;
    }
    throw std::invalid_argument("Unknown pattern: " + std::string(text));
}

std::string num(double value, int digits) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: value — число, digits — знаки после точки.
     * Возвращает: десятичную запись с точкой, без локали.
     */
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", digits, value);
    return buffer;
}

std::string html_escape(std::string_view text) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: text — фрагмент HTML.
     * Возвращает: текст с экранированными &, < и >.
     */
    std::string out;
    out.reserve(text.size());
    for (const char ch : text) {
        if (ch == '&') {
            out += "&amp;";
        } else if (ch == '<') {
            out += "&lt;";
        } else if (ch == '>') {
            out += "&gt;";
        } else {
            out += ch;
        }
    }
    return out;
}

std::string size_label(double size) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: size — длина массива.
     * Возвращает: короткую подпись оси, кратную тысяче — в тысячах.
     */
    const auto n = static_cast<std::size_t>(size);
    if (n >= 1000 && n % 1000 == 0) {
        return std::to_string(n / 1000) + "k";
    }
    return std::to_string(n);
}

std::vector<std::int64_t> expected_values(const rapid_stats::BenchmarkSample& data,
                                          const std::vector<double>& shares) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: data — выборка, shares — доли от 0 до 1.
     * Возвращает: статистики полной сортировки в порядке долей.
     */
    rapid_stats::BenchmarkSample sorted = data;
    std::sort(sorted.begin(), sorted.end());
    std::vector<std::int64_t> values;
    values.reserve(shares.size());
    const std::size_t n = sorted.size();
    for (const double share : shares) {
        auto rank = static_cast<std::size_t>(std::llround(share * static_cast<double>(n - 1))) + 1;
        if (rank > n) {
            rank = n;
        }
        values.push_back(sorted[rank - 1]);
    }
    return values;
}

bool check_exact(std::string_view name, const rapid_stats::BenchmarkSample& data,
                 const std::vector<double>& shares, const char* title) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — алгоритм, data — пример, shares — доли, title — подпись примера.
     * Возвращает: истину, если ответы совпали с полной сортировкой.
     */
    const auto result = rapid_stats::run_exact(name, data, shares, 1);
    const bool ok = result.values == expected_values(data, shares);
    std::cout << (ok ? "[OK] " : "[FAILED] ") << name << "  " << title << '\n';
    return ok;
}

bool check_approximate(std::string_view name, const rapid_stats::BenchmarkSample& data,
                       const std::vector<double>& shares, const char* title) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — алгоритм, data — пример, shares — доли, title — подпись примера.
     * Возвращает: истину, если ошибка ранга не выше 0.25 и неудачных запусков нет.
     */
    const auto result = rapid_stats::run_approximate(name, data, shares, 0.25, 0.05, kSeed, 5);
    const bool ok = result.failure_rate == 0.0 && result.p95_error <= 0.25 + 1e-9;
    std::cout << (ok ? "[OK] " : "[FAILED] ") << name << "  " << title << '\n';
    return ok;
}

bool check_one(std::string_view name) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — один алгоритм каталога.
     * Возвращает: истину, если все короткие примеры этого алгоритма прошли.
     */
    const auto shares = quantiles();
    const rapid_stats::BenchmarkSample small = {9, -1, 5, 3, -7, 3, 8};
    rapid_stats::BenchmarkSample duplicates(30, 0);
    for (std::size_t i = 0; i < duplicates.size(); i += 2) {
        duplicates[i] = 1;
    }
    const auto negatives = rapid_stats::OrderStatisticBenchmark::make_sample(
        64, rapid_stats::SamplePattern::FullInt64, 3);
    const auto random = rapid_stats::OrderStatisticBenchmark::make_sample(
        200, rapid_stats::SamplePattern::Random, 2);

    if (is_exact(name)) {
        const bool small_ok = check_exact(name, small, shares, "маленький");
        const bool duplicates_ok = check_exact(name, duplicates, shares, "повторы");
        const bool negatives_ok = check_exact(name, negatives, shares, "отрицательные");
        const bool one_ok = check_exact(name, random, {0.75}, "один квантиль");
        return small_ok && duplicates_ok && negatives_ok && one_ok;
    }
    if (is_approximate(name)) {
        const bool duplicates_ok = check_approximate(name, duplicates, shares, "повторы");
        const bool negatives_ok = check_approximate(name, negatives, shares, "отрицательные");
        const bool one_ok = check_approximate(name, random, {0.75}, "один квантиль");
        return duplicates_ok && negatives_ok && one_ok;
    }
    throw std::invalid_argument("Unknown algorithm: " + std::string(name));
}

bool check_all() {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: ничего.
     * Возвращает: истину, если короткие примеры всех алгоритмов прошли.
     */
    bool ok = true;
    for (const Algo& algo : kExact) {
        ok = check_one(algo.name) && ok;
    }
    for (const Algo& algo : kApprox) {
        ok = check_one(algo.name) && ok;
    }
    return ok;
}

bool run_command(std::string_view name, const Options& options) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — алгоритм, options — вид выборки, длина и допуск.
     * Возвращает: истину после печати одной строки результата.
     */
    const auto pattern = parse_pattern(options.pattern);
    const auto data =
        rapid_stats::OrderStatisticBenchmark::make_sample(options.size, pattern, options.seed);
    const auto shares = quantiles();
    const char* title = rapid_stats::OrderStatisticBenchmark::pattern_name(pattern);
    std::cout << name << ", " << title << ", n = " << options.size;
    if (is_approximate(name)) {
        const auto result = rapid_stats::run_approximate(
            name, data, shares, options.eps, options.delta, options.seed, options.repeats);
        std::cout << ", eps = " << num(options.eps, 2) << "\n  " << num(result.median_ms, 2)
                  << " мс  p95 = " << num(result.p95_error, 4)
                  << "  fail = " << num(result.failure_rate, 2) << '\n';
        return true;
    }
    if (!is_exact(name)) {
        throw std::invalid_argument("Unknown algorithm: " + std::string(name));
    }
    const auto result = rapid_stats::run_exact(name, data, shares, options.repeats);
    std::cout << "\n  " << num(result.median_ms, 2) << " мс\n";
    return true;
}

void usage() {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: ничего.
     * Возвращает: ничего. Печатает команды в stderr.
     */
    std::cerr
        << "bench_report\n"
        << "bench_report run <algorithm> [--pattern random] [--size N] [--eps 0.05]\n"
        << "    [--delta 0.05] [--seed 1] [--repeats 5]\n"
        << "bench_report check [algorithm]\n"
        << "patterns: random ascending descending almost_sorted many_duplicates all_equal\n"
        << "    two_balanced two_skewed up_then_down full_int64 same_high_bytes low_byte_only\n"
        << "exact: bfprt radix partial adaptive floyd multiple nth\n"
        << "approximate: range sampling approx_median\n";
}

std::string legend(const Algo* algos, std::size_t count) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: algos — имена и цвета, count — сколько линий.
     * Возвращает: HTML-строку легенды.
     */
    std::ostringstream out;
    out << "<div class=\"legend\">";
    for (std::size_t i = 0; i < count; ++i) {
        out << "<span><i style=\"background:" << algos[i].color << "\"></i>"
            << html_escape(algos[i].name) << "</span>";
    }
    out << "</div>";
    return out.str();
}

double map_x(double x, double xmin, double xmax, bool log_x) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: x — значение, xmin и xmax — границы, log_x — логарифм по x.
     * Возвращает: долю от 0 до 1 внутри области графика.
     */
    const double left = log_x ? std::log10(xmin) : xmin;
    const double right = log_x ? std::log10(xmax) : xmax;
    const double value = log_x ? std::log10(x) : x;
    if (right == left) {
        return 0.5;
    }
    return (value - left) / (right - left);
}

double map_y(double y, double ymin, double ymax) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: y — значение, ymin и ymax — границы оси.
     * Возвращает: долю от 0 до 1, ноль — нижний край.
     */
    if (ymax == ymin) {
        return 0.5;
    }
    return (y - ymin) / (ymax - ymin);
}

std::string svg_lines(const std::vector<double>& xs, const std::vector<std::vector<double>>& ys,
                      const Algo* algos, bool log_x, double hline, const char* hlabel,
                      const char* ylabel) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: xs — размеры, ys — линии по алгоритмам, algos — цвета, log_x — логарифм оси n, hline — горизонталь или отрицательное, hlabel — подпись линии, ylabel — подпись оси Y.
     * Возвращает: SVG графика линий.
     */
    const double left = 66;
    const double top = 20;
    const double width = 546;
    const double height = 190;
    double ymax = hline > 0 ? hline : 0;
    for (const auto& line : ys) {
        for (const double value : line) {
            ymax = std::max(ymax, value);
        }
    }
    ymax = std::max(ymax * 1.12, hline > 0 ? hline * 1.8 : 0.0);
    if (ymax <= 0) {
        ymax = 1;
    }
    const double xmin = xs.front();
    double xmax = xs.back();
    if (xmax <= xmin) {
        xmax = xmin * 10;
    }

    std::ostringstream out;
    out << "<svg viewBox=\"0 0 640 275\" role=\"img\">";
    out << "<line x1=\"" << num(left, 1) << "\" y1=\"" << num(top, 1) << "\" x2=\"" << num(left, 1)
        << "\" y2=\"" << num(top + height, 1) << "\" stroke=\"#9ca3af\"/>";
    out << "<line x1=\"" << num(left, 1) << "\" y1=\"" << num(top + height, 1) << "\" x2=\""
        << num(left + width, 1) << "\" y2=\"" << num(top + height, 1) << "\" stroke=\"#e2e4e8\"/>";

    for (int tick = 0; tick <= 4; ++tick) {
        const double value = ymax * tick / 4.0;
        const double py = top + (1.0 - tick / 4.0) * height;
        out << "<line x1=\"" << num(left - 4, 1) << "\" y1=\"" << num(py, 1)
            << "\" x2=\"" << num(left + width, 1) << "\" y2=\"" << num(py, 1)
            << "\" stroke=\"#edf0f2\"/>";
        out << "<text x=\"" << num(left - 8, 1) << "\" y=\"" << num(py + 4, 1)
            << "\" text-anchor=\"end\" class=\"tick\">" << num(value, 2) << "</text>";
    }
    for (std::size_t i = 0; i < xs.size(); ++i) {
        const double px = left + map_x(xs[i], xmin, xmax, log_x) * width;
        out << "<text x=\"" << num(px, 1) << "\" y=\"" << num(top + height + 18, 1)
            << "\" text-anchor=\"middle\" class=\"tick\">" << size_label(xs[i]) << "</text>";
    }
    out << "<text x=\"" << num(left + width / 2, 1) << "\" y=\"" << num(top + height + 43, 1)
        << "\" text-anchor=\"middle\" class=\"axis-title\">Размер массива, элементов</text>";
    out << "<text transform=\"translate(14 " << num(top + height / 2, 1)
        << ") rotate(-90)\" text-anchor=\"middle\" class=\"axis-title\">"
        << html_escape(ylabel) << "</text>";

    if (hline >= 0) {
        const double py = top + (1.0 - map_y(hline, 0, ymax)) * height;
        out << "<line x1=\"" << num(left, 1) << "\" y1=\"" << num(py, 1) << "\" x2=\""
            << num(left + width, 1) << "\" y2=\"" << num(py, 1)
            << "\" stroke=\"#c24141\" stroke-dasharray=\"4 4\"/>";
        out << "<text x=\"" << num(left + width - 4, 1) << "\" y=\"" << num(py - 6, 1)
            << "\" text-anchor=\"end\" class=\"tick\">" << html_escape(hlabel) << "</text>";
    }

    for (std::size_t series = 0; series < ys.size(); ++series) {
        std::ostringstream points;
        for (std::size_t i = 0; i < xs.size() && i < ys[series].size(); ++i) {
            const double px = left + map_x(xs[i], xmin, xmax, log_x) * width;
            const double py = top + (1.0 - map_y(ys[series][i], 0, ymax)) * height;
            if (i != 0) {
                points << ' ';
            }
            points << num(px, 1) << ',' << num(py, 1);
        }
        out << "<polyline fill=\"none\" stroke=\"" << algos[series].color
            << "\" stroke-width=\"2\" points=\"" << points.str() << "\"/>";
        for (std::size_t i = 0; i < xs.size() && i < ys[series].size(); ++i) {
            const double px = left + map_x(xs[i], xmin, xmax, log_x) * width;
            const double py = top + (1.0 - map_y(ys[series][i], 0, ymax)) * height;
            out << "<circle cx=\"" << num(px, 1) << "\" cy=\"" << num(py, 1) << "\" r=\"3\" fill=\""
                << algos[series].color << "\"/>";
        }
    }
    out << "</svg>";
    return out.str();
}

void quartiles(std::vector<double> values, double& low, double& q1, double& mid, double& q3,
               double& high) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: values — ошибки запусков.
     * Возвращает: минимум, квартили и максимум через аргументы.
     */
    if (values.empty()) {
        throw std::invalid_argument("No runs");
    }
    std::sort(values.begin(), values.end());
    const std::size_t n = values.size();
    low = values.front();
    high = values.back();
    q1 = values[n / 4];
    mid = values[n / 2];
    q3 = values[n * 3 / 4];
}

std::string svg_boxes(const std::vector<std::vector<double>>& errors, const Algo* algos,
                      double hline, const char* hlabel) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: errors — ошибки по алгоритмам, algos — цвета, hline — допуск ε, hlabel — подпись линии.
     * Возвращает: SVG boxplot.
     */
    const double left = 66;
    const double top = 20;
    const double width = 546;
    const double height = 190;
    const std::size_t count = errors.size();
    double ymax = hline;
    for (const auto& sample : errors) {
        for (const double value : sample) {
            ymax = std::max(ymax, value);
        }
    }
    ymax = std::max(ymax * 1.12, hline * 1.8);
    if (ymax <= 0) {
        ymax = 1;
    }

    std::ostringstream out;
    out << "<svg viewBox=\"0 0 640 275\" role=\"img\">";
    for (int tick = 0; tick <= 4; ++tick) {
        const double value = ymax * tick / 4.0;
        const double ty = top + (1.0 - tick / 4.0) * height;
        out << "<line x1=\"" << num(left - 4, 1) << "\" y1=\"" << num(ty, 1)
            << "\" x2=\"" << num(left + width, 1) << "\" y2=\"" << num(ty, 1)
            << "\" stroke=\"#edf0f2\"/>";
        out << "<text x=\"" << num(left - 8, 1) << "\" y=\"" << num(ty + 4, 1)
            << "\" text-anchor=\"end\" class=\"tick\">" << num(value, 3) << "</text>";
    }
    out << "<line x1=\"" << num(left, 1) << "\" y1=\"" << num(top + height, 1) << "\" x2=\""
        << num(left + width, 1) << "\" y2=\"" << num(top + height, 1) << "\" stroke=\"#e2e4e8\"/>";
    const double py = top + (1.0 - map_y(hline, 0, ymax)) * height;
    out << "<line x1=\"" << num(left, 1) << "\" y1=\"" << num(py, 1) << "\" x2=\""
        << num(left + width, 1) << "\" y2=\"" << num(py, 1)
        << "\" stroke=\"#c24141\" stroke-dasharray=\"4 4\"/>";
    out << "<text x=\"" << num(left + width - 4, 1) << "\" y=\"" << num(py - 6, 1)
        << "\" text-anchor=\"end\" class=\"tick\">" << html_escape(hlabel) << "</text>";
    out << "<text x=\"" << num(left + width / 2, 1) << "\" y=\"" << num(top + height + 43, 1)
        << "\" text-anchor=\"middle\" class=\"axis-title\">Алгоритм</text>";
    out << "<text transform=\"translate(14 " << num(top + height / 2, 1)
        << ") rotate(-90)\" text-anchor=\"middle\" class=\"axis-title\">Ошибка ранга</text>";

    const double slot = width / static_cast<double>(count);
    for (std::size_t i = 0; i < count; ++i) {
        double low = 0;
        double q1 = 0;
        double mid = 0;
        double q3 = 0;
        double high = 0;
        quartiles(errors[i], low, q1, mid, q3, high);
        const double cx = left + (static_cast<double>(i) + 0.5) * slot;
        const double y_low = top + (1.0 - map_y(low, 0, ymax)) * height;
        const double y_high = top + (1.0 - map_y(high, 0, ymax)) * height;
        const double y_q1 = top + (1.0 - map_y(q1, 0, ymax)) * height;
        const double y_q3 = top + (1.0 - map_y(q3, 0, ymax)) * height;
        const double y_mid = top + (1.0 - map_y(mid, 0, ymax)) * height;
        out << "<line x1=\"" << num(cx, 1) << "\" y1=\"" << num(y_high, 1) << "\" x2=\""
            << num(cx, 1) << "\" y2=\"" << num(y_low, 1) << "\" stroke=\"" << algos[i].color
            << "\"/>";
        out << "<rect x=\"" << num(cx - 16, 1) << "\" y=\"" << num(y_q3, 1)
            << "\" width=\"32\" height=\"" << num(std::max(1.0, y_q1 - y_q3), 1) << "\" fill=\""
            << algos[i].color << "\" fill-opacity=\"0.18\" stroke=\"" << algos[i].color << "\"/>";
        out << "<line x1=\"" << num(cx - 16, 1) << "\" y1=\"" << num(y_mid, 1) << "\" x2=\""
            << num(cx + 16, 1) << "\" y2=\"" << num(y_mid, 1) << "\" stroke=\"" << algos[i].color
            << "\" stroke-width=\"2\"/>";
        out << "<text x=\"" << num(cx, 1) << "\" y=\"" << num(top + height + 18, 1)
            << "\" text-anchor=\"middle\" class=\"tick\">" << html_escape(algos[i].name)
            << "</text>";
    }
    out << "</svg>";
    return out.str();
}


std::string svg_speed_heatmap(const std::vector<std::vector<double>>& times,
                              const Algo* algos, const std::vector<double>& xs,
                              std::size_t baseline) {
    // Тепловая карта: отношение времени базового алгоритма к времени алгоритма.
    const double left = 112, top = 42, cell_w = 92, cell_h = 30;
    const double width = left + cell_w * xs.size() + 12;
    const double height = top + cell_h * times.size() + 34;
    std::ostringstream out;
    out << "<svg viewBox=\"0 0 " << num(width, 0) << " " << num(height, 0)
        << "\" role=\"img\">";
    out << "<text x=\"" << num(left + cell_w * xs.size() / 2, 1)
        << "\" y=\"14\" text-anchor=\"middle\" class=\"axis-title\">Размер массива, элементов</text>";
    out << "<text transform=\"translate(14 " << num(top + cell_h * times.size() / 2, 1)
        << ") rotate(-90)\" text-anchor=\"middle\" class=\"axis-title\">Алгоритм</text>";
    for (std::size_t j = 0; j < xs.size(); ++j) {
        out << "<text x=\"" << num(left + j * cell_w + cell_w / 2, 1)
            << "\" y=\"30\" text-anchor=\"middle\" class=\"tick\">"
            << size_label(xs[j]) << "</text>";
    }
    for (std::size_t i = 0; i < times.size(); ++i) {
        out << "<text x=\"" << num(left - 8, 1) << "\" y=\""
            << num(top + i * cell_h + 19, 1)
            << "\" text-anchor=\"end\" class=\"tick\">"
            << html_escape(algos[i].name) << "</text>";
        for (std::size_t j = 0; j < xs.size(); ++j) {
            const double base = times[baseline][j];
            const double ratio = times[i][j] > 0 ? base / times[i][j] : 0;
            const char* fill = ratio >= 1.0 ? "#b8ded5" : "#f0d7a6";
            const std::string label = num(ratio, 2) + "x";
            out << "<rect x=\"" << num(left + j * cell_w, 1) << "\" y=\""
                << num(top + i * cell_h, 1) << "\" width=\"" << num(cell_w - 2, 1)
                << "\" height=\"" << num(cell_h - 2, 1)
                << "\" rx=\"3\" fill=\"" << fill << "\"/>"
                << "<text x=\"" << num(left + j * cell_w + (cell_w - 2) / 2, 1)
                << "\" y=\"" << num(top + i * cell_h + 18, 1)
                << "\" text-anchor=\"middle\" class=\"heat-value\">" << label << "</text>";
        }
    }
    out << "</svg>";
    return out.str();
}

struct Dot {
    std::string name;
    const char* color;
    double x;
    double y;
};

std::string svg_dots(const std::vector<Dot>& dots, double hline, const char* hlabel) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: dots — точки алгоритмов, hline — допуск ε, hlabel — подпись линии.
     * Возвращает: SVG диаграммы время—точность.
     */
    const double left = 66;
    const double top = 20;
    const double width = 546;
    const double height = 190;
    double xmax = 1;
    double ymax = hline;
    for (const Dot& dot : dots) {
        xmax = std::max(xmax, dot.x);
        ymax = std::max(ymax, dot.y);
    }
    xmax *= 1.25;
    ymax = std::max(ymax * 1.2, hline * 1.8);

    std::ostringstream out;
    out << "<svg viewBox=\"0 0 640 285\" role=\"img\">";
    out << "<line x1=\"" << num(left, 1) << "\" y1=\"" << num(top + height, 1) << "\" x2=\""
        << num(left + width, 1) << "\" y2=\"" << num(top + height, 1) << "\" stroke=\"#e2e4e8\"/>";
    out << "<line x1=\"" << num(left, 1) << "\" y1=\"" << num(top, 1) << "\" x2=\"" << num(left, 1)
        << "\" y2=\"" << num(top + height, 1) << "\" stroke=\"#9ca3af\"/>";
    for (int tick = 0; tick <= 4; ++tick) {
        const double value = ymax * tick / 4.0;
        const double ty = top + (1.0 - tick / 4.0) * height;
        out << "<line x1=\"" << num(left - 4, 1) << "\" y1=\"" << num(ty, 1)
            << "\" x2=\"" << num(left + width, 1) << "\" y2=\"" << num(ty, 1)
            << "\" stroke=\"#edf0f2\"/>";
        out << "<text x=\"" << num(left - 8, 1) << "\" y=\"" << num(ty + 4, 1)
            << "\" text-anchor=\"end\" class=\"tick\">" << num(value, 3) << "</text>";
    }
    out << "<text x=\"" << num(left + width / 2, 1) << "\" y=\"" << num(top + height + 43, 1)
        << "\" text-anchor=\"middle\" class=\"axis-title\">Медианное время, мс</text>";
    const double py = top + (1.0 - map_y(hline, 0, ymax)) * height;
    out << "<line x1=\"" << num(left, 1) << "\" y1=\"" << num(py, 1) << "\" x2=\""
        << num(left + width, 1) << "\" y2=\"" << num(py, 1)
        << "\" stroke=\"#c24141\" stroke-dasharray=\"4 4\"/>";
    out << "<text x=\"" << num(left + 8, 1) << "\" y=\"" << num(py - 6, 1) << "\" class=\"tick\">"
        << html_escape(hlabel) << "</text>";
    out << "<text transform=\"translate(14 " << num(top + height / 2, 1)
        << ") rotate(-90)\" text-anchor=\"middle\" class=\"axis-title\">Ошибка по рангу</text>";

    for (const Dot& dot : dots) {
        const double px = left + map_x(dot.x, 0, xmax, false) * width;
        const double point_y = top + (1.0 - map_y(dot.y, 0, ymax)) * height;
        out << "<circle cx=\"" << num(px, 1) << "\" cy=\"" << num(point_y, 1)
            << "\" r=\"5\" fill=\"" << dot.color << "\"/>";
        out << "<text x=\"" << num(px + 8, 1) << "\" y=\"" << num(point_y + 4, 1)
            << "\" class=\"tick\">" << html_escape(dot.name) << "</text>";
    }
    out << "</svg>";
    return out.str();
}

std::string card(const std::string& title, const std::string& note, const std::string& body) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: title — заголовок, note — пояснение, body — SVG.
     * Возвращает: HTML-карточку.
     */
    return "<article class=\"card\"><h3>" + html_escape(title) + "</h3><p class=\"note\">" +
           html_escape(note) + "</p>" + body + "</article>";
}

void write_report() {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: ничего.
     * Возвращает: ничего. Пишет report.html в текущий каталог.
     */
    const auto shares = quantiles();
    const std::size_t pattern_count = sizeof(kPatterns) / sizeof(kPatterns[0]);
    const std::size_t size_count = sizeof(kSizes) / sizeof(kSizes[0]);
    const std::size_t exact_count = sizeof(kExact) / sizeof(kExact[0]);
    const std::size_t approx_count = sizeof(kApprox) / sizeof(kApprox[0]);
    const std::size_t last = size_count - 1;

    std::vector<std::vector<std::vector<double>>> exact_ms(
        pattern_count,
        std::vector<std::vector<double>>(size_count, std::vector<double>(exact_count)));

    for (std::size_t p = 0; p < pattern_count; ++p) {
        for (std::size_t s = 0; s < size_count; ++s) {
            const auto data =
                rapid_stats::OrderStatisticBenchmark::make_sample(kSizes[s], kPatterns[p], kSeed);
            std::cout << rapid_stats::OrderStatisticBenchmark::pattern_name(kPatterns[p])
                      << ", n = " << kSizes[s] << std::endl;
            for (std::size_t a = 0; a < exact_count; ++a) {
                const auto result = rapid_stats::run_exact(kExact[a].name, data, shares, kRepeats);
                exact_ms[p][s][a] = result.median_ms;
            }
        }
    }

    std::vector<std::vector<double>> approx_ms(approx_count);
    std::vector<std::vector<double>> approx_fail(approx_count);
    std::vector<double> approx_p95(approx_count);
    for (std::size_t a = 0; a < approx_count; ++a) {
        approx_ms[a].resize(size_count);
        approx_fail[a].resize(size_count);
    }
    for (std::size_t s = 0; s < size_count; ++s) {
        const auto data = rapid_stats::OrderStatisticBenchmark::make_sample(
            kSizes[s], rapid_stats::SamplePattern::Random, kSeed);
        std::cout << "приближённые, n = " << kSizes[s] << std::endl;
        for (std::size_t a = 0; a < approx_count; ++a) {
            const auto result = rapid_stats::run_approximate(kApprox[a].name, data, shares, kEps,
                                                             kDelta, kSeed, kRepeats);
            approx_ms[a][s] = result.median_ms;
            approx_fail[a][s] = result.failure_rate;
            if (s == last) {
                approx_p95[a] = result.p95_error;
            }
        }
    }

    const auto box_data = rapid_stats::OrderStatisticBenchmark::make_sample(
        kBoxSize, rapid_stats::SamplePattern::Random, kSeed);
    std::vector<std::vector<double>> boxes(approx_count);
    std::cout << "boxplot, n = " << kBoxSize << std::endl;
    for (std::size_t a = 0; a < approx_count; ++a) {
        const auto result = rapid_stats::run_approximate(kApprox[a].name, box_data, shares, kEps,
                                                         kDelta, kSeed, kBoxRuns);
        boxes[a] = result.run_errors;
    }

    const double eps_grid[] = {0.01, 0.05, 0.1};
    const auto scatter_data = rapid_stats::OrderStatisticBenchmark::make_sample(
        kBoxSize, rapid_stats::SamplePattern::Random, kSeed);
    std::vector<Dot> dots;
    for (std::size_t a = 0; a < approx_count; ++a) {
        for (const double eps : eps_grid) {
            const auto result = rapid_stats::run_approximate(kApprox[a].name, scatter_data, shares,
                                                             eps, kDelta, kSeed, kRepeats);
            dots.push_back(Dot{std::string(kApprox[a].name) + " " + num(eps, 2), kApprox[a].color,
                               result.median_ms, result.p95_error});
        }
    }

    std::vector<double> xs(kSizes, kSizes + size_count);
    std::ostringstream html;
    html << "<!DOCTYPE html><html lang=\"ru\"><head><meta charset=\"utf-8\">"
         << "<title>Скорость порядковых статистик</title><style>"
         << "body{margin:0;background:#f4f5f7;color:#1c1c1c;"
         << "font:15px/1.45 -apple-system,BlinkMacSystemFont,sans-serif;}"
         << "main{max-width:1100px;margin:0 auto;padding:32px 20px 64px;}"
         << "h1{font-size:22px;font-weight:600;margin:0 0 4px;}"
         << "h2{font-size:16px;font-weight:600;margin:32px 0 12px;}"
         << "h3{font-size:14px;font-weight:600;margin:0 0 2px;}"
         << ".note{color:#666;margin:0 0 12px;font-size:13px;}"
         << ".card{background:#fff;border:1px solid #e2e4e8;border-radius:8px;padding:16px;}"
         << ".charts{display:grid;grid-template-columns:1fr 1fr;gap:16px;}"
         << ".table-wrap{overflow-x:auto;background:#fff;border:1px solid "
            "#e2e4e8;border-radius:8px;}"
         << "table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums;}"
         << "th,td{text-align:right;padding:6px 8px;border-bottom:1px solid #eee;font-weight:400;}"
         << "th:first-child,td:first-child{text-align:left;}"
         << "th{color:#666;font-size:12px;}"
         << ".legend{display:flex;flex-wrap:wrap;gap:10px 16px;margin:0 0 12px;font-size:13px;}"
         << ".legend "
            "i{display:inline-block;width:10px;height:10px;border-radius:50%;margin-right:6px;}"
         << "svg{width:100%;height:auto;display:block;}"
         << ".heat-value{fill:#24313a;font-size:12px;font-weight:600;font-family:Arial,sans-serif;}"
         << ".axis-title{fill:#4b5563;font-size:11px;font-weight:600;font-family:-apple-system,BlinkMacSystemFont,sans-serif;}"
         << ".tick{fill:#777;font-size:11px;font-family:-apple-system,BlinkMacSystemFont,sans-"
            "serif;}"
         << "@media(max-width:800px){.charts{grid-template-columns:1fr;}}"
         << "</style></head><body><main>"
         << "<h1>Скорость порядковых статистик</h1>"
         << "<p class=\"note\">Один и тот же массив на все алгоритмы. Время — медиана " << kRepeats
         << " запусков, без копирования и проверки.</p>";

    html << "<h2>Точные алгоритмы</h2><div class=\"table-wrap\"><table><tr><th>выборка</th>";
    for (const Algo& algo : kExact) {
        html << "<th>" << html_escape(algo.name) << "</th>";
    }
    html << "</tr>";
    for (std::size_t p = 0; p < pattern_count; ++p) {
        double best = exact_ms[p][last][0];
        for (std::size_t a = 1; a < exact_count; ++a) {
            best = std::min(best, exact_ms[p][last][a]);
        }
        html << "<tr><td>"
             << html_escape(rapid_stats::OrderStatisticBenchmark::pattern_name(kPatterns[p]))
             << "</td>";
        for (std::size_t a = 0; a < exact_count; ++a) {
            const bool fastest = exact_ms[p][last][a] == best;
            html << "<td>" << (fastest ? "<b>" : "") << num(exact_ms[p][last][a], 2)
                 << (fastest ? "</b>" : "") << "</td>";
        }
        html << "</tr>";
    }
    html << "</table></div><p class=\"note\">Миллисекунды при n = " << kSizes[last]
         << ". Жирным отмечен самый быстрый в строке.</p>";

    html << legend(kExact, exact_count) << "<div class=\"charts\">";
    for (std::size_t p = 0; p < pattern_count; ++p) {
        std::vector<std::vector<double>> lines(exact_count);
        for (std::size_t a = 0; a < exact_count; ++a) {
            for (std::size_t s = 0; s < size_count; ++s) {
                lines[a].push_back(exact_ms[p][s][a]);
            }
        }
        html << card(rapid_stats::OrderStatisticBenchmark::pattern_name(kPatterns[p]),
                     "Время от размера массива", svg_lines(xs, lines, kExact, true, -1, "", "мс"));
    }
    html << "</div>";

    html << "<h2>Относительная скорость точных алгоритмов</h2>"
         << "<p class=\"note\">Значение рассчитывается как время std::nth_element / время алгоритма. "
         << "Больше 1× — алгоритм быстрее базового; меньше 1× — медленнее.</p>"
         << "<div class=\"charts\">";
    std::size_t baseline = 0;
    for (std::size_t a = 0; a < exact_count; ++a) {
        if (std::string_view(kExact[a].name) == "nth") baseline = a;
    }
    for (std::size_t p = 0; p < pattern_count; ++p) {
        std::vector<std::vector<double>> matrix(exact_count, std::vector<double>(size_count));
        for (std::size_t a = 0; a < exact_count; ++a) {
            for (std::size_t z = 0; z < size_count; ++z) matrix[a][z] = exact_ms[p][z][a];
        }
        html << card(rapid_stats::OrderStatisticBenchmark::pattern_name(kPatterns[p]),
                     "Отношение времени базового алгоритма к времени сравниваемого алгоритма",
                     svg_speed_heatmap(matrix, kExact, xs, baseline));
    }
    html << "</div>";

    html << "<h2>Приближённые, случайный массив</h2><div class=\"table-wrap\"><table>"
         << "<tr><th>алгоритм</th><th>время, мс</th><th>p95</th><th>fail</th></tr>";
    for (std::size_t a = 0; a < approx_count; ++a) {
        html << "<tr><td>" << html_escape(kApprox[a].name) << "</td><td>"
             << num(approx_ms[a][last], 2) << "</td><td>" << num(approx_p95[a], 4) << "</td><td>"
             << num(approx_fail[a][last], 2) << "</td></tr>";
    }
    html << "</table></div><p class=\"note\">n = " << kSizes[last] << ", eps = " << num(kEps, 2)
         << ", delta = " << num(kDelta, 2) << ".</p>";
    html << legend(kApprox, approx_count) << "<div class=\"charts\">";
    html << card("Время от размера", "Медиана запусков, eps = 0.05",
                 svg_lines(xs, approx_ms, kApprox, true, -1, "", "мс"));
    html << card("Ошибка по рангу", "50 запусков, n = 10000",
                 svg_boxes(boxes, kApprox, kEps, "ε = 0.05"));
    html << card("Доля неудач", "Ошибка выше eps",
                 svg_lines(xs, approx_fail, kApprox, true, kDelta, "δ = 0.05", "доля"));
    html << card("Время и точность", "Три допуска: 0.01, 0.05, 0.1",
                 svg_dots(dots, kEps, "ε = 0.05"));
    html << "</div></main></body></html>\n";

    std::ofstream file("report.html");
    if (!file) {
        throw std::runtime_error("Cannot write report.html");
    }
    file << html.str();
    std::cout << "report.html\n";
}

} // namespace

int main(int argc, char** argv) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: argv — check, run или пусто для отчёта.
     * Возвращает: 0, если команда прошла.
     */
    try {
        if (argc < 2) {
            write_report();
            return 0;
        }
        const std::string_view command = argv[1];
        if (command == "check") {
            if (argc == 2) {
                return check_all() ? 0 : 1;
            }
            if (argc == 3) {
                return check_one(argv[2]) ? 0 : 1;
            }
            usage();
            return 1;
        }
        if (command == "run") {
            if (argc < 3) {
                usage();
                return 1;
            }
            Options options;
            const std::string name = argv[2];
            for (int i = 3; i < argc; ++i) {
                const std::string flag = argv[i];
                if (i + 1 >= argc) {
                    usage();
                    return 1;
                }
                const std::string value = argv[++i];
                if (flag == "--pattern") {
                    options.pattern = value;
                } else if (flag == "--size") {
                    options.size = static_cast<std::size_t>(std::stoull(value));
                } else if (flag == "--eps") {
                    options.eps = std::stod(value);
                } else if (flag == "--delta") {
                    options.delta = std::stod(value);
                } else if (flag == "--seed") {
                    options.seed = static_cast<std::uint64_t>(std::stoull(value));
                } else if (flag == "--repeats") {
                    options.repeats = static_cast<std::size_t>(std::stoull(value));
                } else {
                    usage();
                    return 1;
                }
            }
            return run_command(name, options) ? 0 : 1;
        }
        usage();
        return 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
