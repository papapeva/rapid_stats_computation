#include "algorithm_catalog.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using rapid_stats::OrderStatisticBenchmark;
using rapid_stats::SamplePattern;

struct Algo {
    const char* name;
    const char* color;
};

struct Dot {
    std::string name;
    const char* color;
    double x;
    double y;
};

const Algo kExact[] = {
    {"bfprt", "#3b6ea5"},         {"radix", "#d97706"}, {"partial", "#2f7d4a"},
    {"adaptive", "#9b3a4a"},      {"floyd", "#6b5b95"}, {"multiple", "#1f7a8c"},
    {"multiple_rank", "#0f766e"}, {"nth", "#8a8f98"},
};
const Algo kApprox[] = {
    {"range", "#3b6ea5"}, {"sampling", "#d97706"}, {"approx_median", "#2f7d4a"}};
const struct {
    const char* key;
    SamplePattern value;
} kPatterns[] = {
    {"random", SamplePattern::Random},
    {"ascending", SamplePattern::Ascending},
    {"descending", SamplePattern::Descending},
    {"almost_sorted", SamplePattern::AlmostSorted},
    {"many_duplicates", SamplePattern::ManyDuplicates},
    {"all_equal", SamplePattern::AllEqual},
    {"two_balanced", SamplePattern::TwoValuesBalanced},
    {"two_skewed", SamplePattern::TwoValuesSkewed},
    {"up_then_down", SamplePattern::UpThenDown},
    {"full_int64", SamplePattern::FullInt64},
    {"same_high_bytes", SamplePattern::SameHighBytes},
    {"low_byte_only", SamplePattern::LowByteOnly},
};

const std::size_t kSizes[] = {10000, 30000, 100000, 300000};
const std::size_t kRepeats = 5;
const std::size_t kBoxRuns = 50;
const std::size_t kBoxSize = 10000;
const double kEps = 0.05;
const double kDelta = 0.05;
const std::uint64_t kSeed = 1;
const std::vector<double> kQuantiles = {0, 0.01, 0.25, 0.5, 0.75, 0.99, 1};

std::string num(double value, int digits = 1) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: value — число, digits — знаки после точки.
     * Возвращает: строку числа с точкой.
     */
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", digits, value);
    return buf;
}

bool check_one(std::string_view name) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: name — имя алгоритма каталога.
     * Возвращает: истину, если короткие проверки алгоритма прошли.
     */
    const bool exact = std::any_of(std::begin(kExact), std::end(kExact),
                                   [&](const Algo& a) { return a.name == name; });
    const bool approx = std::any_of(std::begin(kApprox), std::end(kApprox),
                                    [&](const Algo& a) { return a.name == name; });
    if (!exact && !approx) {
        throw std::invalid_argument("Unknown algorithm: " + std::string(name));
    }

    const rapid_stats::BenchmarkSample small = {9, -1, 5, 3, -7, 3, 8};
    rapid_stats::BenchmarkSample dups(30, 0);
    for (std::size_t i = 0; i < dups.size(); i += 2) {
        dups[i] = 1;
    }
    const auto neg = OrderStatisticBenchmark::make_sample(64, SamplePattern::FullInt64, 3);
    const auto rnd = OrderStatisticBenchmark::make_sample(200, SamplePattern::Random, 2);

    const struct {
        const char* title;
        const rapid_stats::BenchmarkSample& data;
        std::vector<double> shares;
    } cases[] = {
        {"маленький", small, kQuantiles},
        {"повторы", dups, kQuantiles},
        {"отрицательные", neg, kQuantiles},
        {"один квантиль", rnd, {0.75}},
    };

    bool all_ok = true;
    for (std::size_t i = exact ? 0 : 1; i < std::size(cases); ++i) {
        const auto& c = cases[i];
        bool ok = false;
        if (exact) {
            auto sorted = c.data;
            std::sort(sorted.begin(), sorted.end());
            std::vector<std::int64_t> expected;
            for (const double s : c.shares) {
                const auto rank =
                    std::min(sorted.size(), static_cast<std::size_t>(std::llround(
                                                s * static_cast<double>(sorted.size() - 1))) +
                                                1);
                expected.push_back(sorted[rank - 1]);
            }
            ok = rapid_stats::run_exact(name, c.data, c.shares, 1).values == expected;
        } else {
            const auto res =
                rapid_stats::run_approximate(name, c.data, c.shares, 0.25, 0.05, kSeed, 5);
            ok = res.failure_rate == 0.0 && res.p95_error <= 0.25 + 1e-9;
        }
        std::cout << (ok ? "[OK] " : "[FAILED] ") << name << "  " << c.title << '\n';
        all_ok = all_ok && ok;
    }
    return all_ok;
}

std::string svg_lines(const std::vector<double>& xs, const std::vector<std::vector<double>>& ys,
                      const Algo* algos, double hline, const char* hlabel, const char* ylabel) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: xs — размеры, ys — линии по алгоритмам, algos — цвета, hline — порог, hlabel и ylabel — подписи.
     * Возвращает: SVG линейного графика.
     */
    double ymax = hline > 0 ? hline : 0.0;
    for (const auto& line : ys) {
        for (const double v : line) {
            ymax = std::max(ymax, v);
        }
    }
    ymax = std::max({1.0, ymax * 1.12, hline > 0 ? hline * 1.8 : 0.0});
    const double lmin = std::log10(xs.front());
    const double lmax = std::log10(xs.back() > xs.front() ? xs.back() : xs.front() * 10.0);

    std::ostringstream out;
    out << "<svg viewBox=\"0 0 640 250\" role=\"img\">"
        << "<line x1=\"52\" y1=\"16\" x2=\"52\" y2=\"216\" stroke=\"#e2e4e8\"/>"
        << "<line x1=\"52\" y1=\"216\" x2=\"612\" y2=\"216\" stroke=\"#e2e4e8\"/>"
        << "<text x=\"14\" y=\"20\" class=\"tick\">" << ylabel << "</text>";
    for (const double x : xs) {
        const double px = 52.0 + (std::log10(x) - lmin) / (lmax - lmin) * 560.0;
        out << "<text x=\"" << num(px) << "\" y=\"234\" text-anchor=\"middle\" class=\"tick\">"
            << static_cast<std::size_t>(x / 1000.0) << "k</text>";
    }
    if (hline >= 0) {
        const double py = 16.0 + (1.0 - hline / ymax) * 200.0;
        out << "<line x1=\"52\" y1=\"" << num(py) << "\" x2=\"612\" y2=\"" << num(py)
            << "\" stroke=\"#c24141\" stroke-dasharray=\"4 4\"/>"
            << "<text x=\"608\" y=\"" << num(py - 6.0) << "\" text-anchor=\"end\" class=\"tick\">"
            << hlabel << "</text>";
    }
    for (std::size_t s = 0; s < ys.size(); ++s) {
        std::ostringstream pts;
        std::ostringstream dots;
        for (std::size_t i = 0; i < xs.size() && i < ys[s].size(); ++i) {
            const double px = 52.0 + (std::log10(xs[i]) - lmin) / (lmax - lmin) * 560.0;
            const double py = 16.0 + (1.0 - ys[s][i] / ymax) * 200.0;
            pts << (i ? " " : "") << num(px) << ',' << num(py);
            dots << "<circle cx=\"" << num(px) << "\" cy=\"" << num(py) << "\" r=\"3\" fill=\""
                 << algos[s].color << "\"/>";
        }
        out << "<polyline fill=\"none\" stroke=\"" << algos[s].color
            << "\" stroke-width=\"2\" points=\"" << pts.str() << "\"/>" << dots.str();
    }
    return out.str() + "</svg>";
}

std::string svg_boxes(std::vector<std::vector<double>> errors, const Algo* algos, double hline,
                      const char* hlabel) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: errors — ошибки по алгоритмам, algos — цвета, hline — допуск, hlabel — подпись.
     * Возвращает: SVG boxplot.
     */
    double ymax = hline;
    for (const auto& sample : errors) {
        for (const double v : sample) {
            ymax = std::max(ymax, v);
        }
    }
    ymax = std::max({1.0, ymax * 1.12, hline * 1.8});

    std::ostringstream out;
    const double py_line = 16.0 + (1.0 - hline / ymax) * 200.0;
    out << "<svg viewBox=\"0 0 640 250\" role=\"img\">"
        << "<line x1=\"52\" y1=\"216\" x2=\"612\" y2=\"216\" stroke=\"#e2e4e8\"/>"
        << "<line x1=\"52\" y1=\"" << num(py_line) << "\" x2=\"612\" y2=\"" << num(py_line)
        << "\" stroke=\"#c24141\" stroke-dasharray=\"4 4\"/>"
        << "<text x=\"608\" y=\"" << num(py_line - 6.0) << "\" text-anchor=\"end\" class=\"tick\">"
        << hlabel << "</text>";

    const double slot = 560.0 / static_cast<double>(errors.size());
    for (std::size_t i = 0; i < errors.size(); ++i) {
        auto& v = errors[i];
        std::sort(v.begin(), v.end());
        const std::size_t n = v.size();
        const double cx = 52.0 + (static_cast<double>(i) + 0.5) * slot;
        const double y_low = 16.0 + (1.0 - v.front() / ymax) * 200.0;
        const double y_q1 = 16.0 + (1.0 - v[n / 4] / ymax) * 200.0;
        const double y_mid = 16.0 + (1.0 - v[n / 2] / ymax) * 200.0;
        const double y_q3 = 16.0 + (1.0 - v[n * 3 / 4] / ymax) * 200.0;
        const double y_high = 16.0 + (1.0 - v.back() / ymax) * 200.0;
        out << "<line x1=\"" << num(cx) << "\" y1=\"" << num(y_high) << "\" x2=\"" << num(cx)
            << "\" y2=\"" << num(y_low) << "\" stroke=\"" << algos[i].color << "\"/>"
            << "<rect x=\"" << num(cx - 16.0) << "\" y=\"" << num(y_q3)
            << "\" width=\"32\" height=\"" << num(std::max(1.0, y_q1 - y_q3)) << "\" fill=\""
            << algos[i].color << "\" fill-opacity=\"0.18\" stroke=\"" << algos[i].color << "\"/>"
            << "<line x1=\"" << num(cx - 16.0) << "\" y1=\"" << num(y_mid) << "\" x2=\""
            << num(cx + 16.0) << "\" y2=\"" << num(y_mid) << "\" stroke=\"" << algos[i].color
            << "\" stroke-width=\"2\"/>"
            << "<text x=\"" << num(cx) << "\" y=\"234\" text-anchor=\"middle\" class=\"tick\">"
            << algos[i].name << "</text>";
    }
    return out.str() + "</svg>";
}

std::string svg_dots(const std::vector<Dot>& dots, double hline, const char* hlabel) {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: dots — точки алгоритмов, hline — допуск, hlabel — подпись.
     * Возвращает: SVG диаграммы время—точность.
     */
    double xmax = 1.0;
    double ymax = hline;
    for (const Dot& d : dots) {
        xmax = std::max(xmax, d.x);
        ymax = std::max(ymax, d.y);
    }
    xmax *= 1.25;
    ymax = std::max(ymax * 1.2, hline * 1.8);

    std::ostringstream out;
    const double py_line = 16.0 + (1.0 - hline / ymax) * 200.0;
    out << "<svg viewBox=\"0 0 640 270\" role=\"img\">"
        << "<line x1=\"52\" y1=\"216\" x2=\"612\" y2=\"216\" stroke=\"#e2e4e8\"/>"
        << "<line x1=\"52\" y1=\"16\" x2=\"52\" y2=\"216\" stroke=\"#e2e4e8\"/>"
        << "<line x1=\"52\" y1=\"" << num(py_line) << "\" x2=\"612\" y2=\"" << num(py_line)
        << "\" stroke=\"#c24141\" stroke-dasharray=\"4 4\"/>"
        << "<text x=\"60\" y=\"" << num(py_line - 6.0) << "\" class=\"tick\">" << hlabel
        << "</text>"
        << "<text x=\"612\" y=\"248\" text-anchor=\"end\" class=\"tick\">медианное время, "
           "мс</text>";
    for (const Dot& d : dots) {
        const double px = 52.0 + d.x / xmax * 560.0;
        const double py = 16.0 + (1.0 - d.y / ymax) * 200.0;
        out << "<circle cx=\"" << num(px) << "\" cy=\"" << num(py) << "\" r=\"5\" fill=\""
            << d.color << "\"/><text x=\"" << num(px + 8.0) << "\" y=\"" << num(py + 4.0)
            << "\" class=\"tick\">" << d.name << "</text>";
    }
    return out.str() + "</svg>";
}

void write_report() {
    /*
     * Автор: Viktor Hlyupin
     * Принимает: ничего.
     * Возвращает: ничего. Пишет report.html в текущий каталог.
     */
    const std::size_t p_cnt = std::size(kPatterns);
    const std::size_t s_cnt = std::size(kSizes);
    const std::size_t e_cnt = std::size(kExact);
    const std::size_t a_cnt = std::size(kApprox);
    const std::size_t last = s_cnt - 1;

    std::vector<std::vector<std::vector<double>>> exact_ms(
        p_cnt, std::vector<std::vector<double>>(e_cnt, std::vector<double>(s_cnt)));
    for (std::size_t p = 0; p < p_cnt; ++p) {
        for (std::size_t s = 0; s < s_cnt; ++s) {
            const auto data =
                OrderStatisticBenchmark::make_sample(kSizes[s], kPatterns[p].value, kSeed);
            std::cout << OrderStatisticBenchmark::pattern_name(kPatterns[p].value)
                      << ", n = " << kSizes[s] << std::endl;
            for (std::size_t a = 0; a < e_cnt; ++a) {
                exact_ms[p][a][s] =
                    rapid_stats::run_exact(kExact[a].name, data, kQuantiles, kRepeats).median_ms;
            }
        }
    }

    std::vector<std::vector<double>> approx_ms(a_cnt, std::vector<double>(s_cnt));
    std::vector<std::vector<double>> approx_fail(a_cnt, std::vector<double>(s_cnt));
    std::vector<double> approx_p95(a_cnt);
    for (std::size_t s = 0; s < s_cnt; ++s) {
        const auto data =
            OrderStatisticBenchmark::make_sample(kSizes[s], SamplePattern::Random, kSeed);
        std::cout << "приближённые, n = " << kSizes[s] << std::endl;
        for (std::size_t a = 0; a < a_cnt; ++a) {
            const auto res = rapid_stats::run_approximate(kApprox[a].name, data, kQuantiles, kEps,
                                                          kDelta, kSeed, kRepeats);
            approx_ms[a][s] = res.median_ms;
            approx_fail[a][s] = res.failure_rate;
            if (s == last) {
                approx_p95[a] = res.p95_error;
            }
        }
    }

    const auto box_data =
        OrderStatisticBenchmark::make_sample(kBoxSize, SamplePattern::Random, kSeed);
    std::vector<std::vector<double>> boxes(a_cnt);
    std::vector<Dot> dots;
    std::cout << "boxplot, n = " << kBoxSize << std::endl;
    for (std::size_t a = 0; a < a_cnt; ++a) {
        boxes[a] = rapid_stats::run_approximate(kApprox[a].name, box_data, kQuantiles, kEps, kDelta,
                                                kSeed, kBoxRuns)
                       .run_errors;
        for (const double eps : {0.01, 0.05, 0.1}) {
            const auto res = rapid_stats::run_approximate(kApprox[a].name, box_data, kQuantiles,
                                                          eps, kDelta, kSeed, kRepeats);
            dots.push_back({std::string(kApprox[a].name) + " " + num(eps, 2), kApprox[a].color,
                            res.median_ms, res.p95_error});
        }
    }

    std::vector<double> xs(kSizes, kSizes + s_cnt);
    std::ostringstream html;
    html
        << R"(<!DOCTYPE html><html lang="ru"><head><meta charset="utf-8"><title>Скорость порядковых статистик</title><style>
body{margin:0;background:#f4f5f7;color:#1c1c1c;font:15px/1.45 sans-serif;}
main{max-width:1100px;margin:0 auto;padding:32px 20px 64px;}
h1{font-size:22px;margin:0 0 4px;} h2{font-size:16px;margin:32px 0 12px;}
h3{font-size:14px;margin:0 0 2px;} .note{color:#666;margin:0 0 12px;font-size:13px;}
.card{background:#fff;border:1px solid #e2e4e8;border-radius:8px;padding:16px;}
.charts{display:grid;grid-template-columns:1fr 1fr;gap:16px;}
.table-wrap{overflow-x:auto;background:#fff;border:1px solid #e2e4e8;border-radius:8px;}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums;}
th,td{text-align:right;padding:6px 8px;border-bottom:1px solid #eee;font-weight:400;}
th:first-child,td:first-child{text-align:left;} th{color:#666;font-size:12px;}
.legend{display:flex;flex-wrap:wrap;gap:10px 16px;margin:0 0 12px;font-size:13px;}
.legend i{display:inline-block;width:10px;height:10px;border-radius:50%;margin-right:6px;}
svg{width:100%;height:auto;display:block;} .tick{fill:#777;font-size:11px;font-family:sans-serif;}
@media(max-width:800px){.charts{grid-template-columns:1fr;}}
</style></head><body><main><h1>Скорость порядковых статистик</h1>
<p class="note">Один и тот же массив на все алгоритмы. Медиана )"
        << kRepeats
        << " запусков.</p><h2>Точные алгоритмы</h2><div "
           "class=\"table-wrap\"><table><tr><th>выборка</th>";
    for (const Algo& algo : kExact) {
        html << "<th>" << algo.name << "</th>";
    }
    html << "</tr>";
    for (std::size_t p = 0; p < p_cnt; ++p) {
        double best = exact_ms[p][0][last];
        for (std::size_t a = 1; a < e_cnt; ++a) {
            best = std::min(best, exact_ms[p][a][last]);
        }
        html << "<tr><td>" << OrderStatisticBenchmark::pattern_name(kPatterns[p].value) << "</td>";
        for (std::size_t a = 0; a < e_cnt; ++a) {
            const bool fast = exact_ms[p][a][last] == best;
            html << "<td>" << (fast ? "<b>" : "") << num(exact_ms[p][a][last], 2)
                 << (fast ? "</b>" : "") << "</td>";
        }
        html << "</tr>";
    }
    html << "</table></div><p class=\"note\">Миллисекунды при n = " << kSizes[last]
         << ".</p><div class=\"legend\">";
    for (const Algo& algo : kExact) {
        html << "<span><i style=\"background:" << algo.color << "\"></i>" << algo.name << "</span>";
    }
    html << "</div><div class=\"charts\">";
    for (std::size_t p = 0; p < p_cnt; ++p) {
        html << "<article class=\"card\"><h3>"
             << OrderStatisticBenchmark::pattern_name(kPatterns[p].value)
             << "</h3><p class=\"note\">Время от размера массива</p>"
             << svg_lines(xs, exact_ms[p], kExact, -1, "", "мс") << "</article>";
    }
    html << "</div><h2>Приближённые, случайный массив</h2><div class=\"table-wrap\"><table>"
         << "<tr><th>алгоритм</th><th>время, мс</th><th>p95</th><th>fail</th></tr>";
    for (std::size_t a = 0; a < a_cnt; ++a) {
        html << "<tr><td>" << kApprox[a].name << "</td><td>" << num(approx_ms[a][last], 2)
             << "</td><td>" << num(approx_p95[a], 4) << "</td><td>" << num(approx_fail[a][last], 2)
             << "</td></tr>";
    }
    html << "</table></div><p class=\"note\">n = " << kSizes[last] << ", eps = " << num(kEps, 2)
         << ", delta = " << num(kDelta, 2) << ".</p><div class=\"legend\">";
    for (const Algo& algo : kApprox) {
        html << "<span><i style=\"background:" << algo.color << "\"></i>" << algo.name << "</span>";
    }
    html << "</div><div class=\"charts\">"
         << "<article class=\"card\"><h3>Время от размера</h3><p class=\"note\">eps = 0.05</p>"
         << svg_lines(xs, approx_ms, kApprox, -1, "", "мс") << "</article>"
         << "<article class=\"card\"><h3>Ошибка по рангу</h3><p class=\"note\">50 запусков, n = "
            "10000</p>"
         << svg_boxes(boxes, kApprox, kEps, "ε = 0.05") << "</article>"
         << "<article class=\"card\"><h3>Доля неудач</h3><p class=\"note\">Ошибка выше eps</p>"
         << svg_lines(xs, approx_fail, kApprox, kDelta, "δ = 0.05", "доля") << "</article>"
         << "<article class=\"card\"><h3>Время и точность</h3><p class=\"note\">eps: 0.01, 0.05, "
            "0.1</p>"
         << svg_dots(dots, kEps, "ε = 0.05") << "</article>"
         << "</div></main></body></html>\n";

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
        const std::string_view cmd = argv[1];
        if (cmd == "check") {
            if (argc == 3) {
                return check_one(argv[2]) ? 0 : 1;
            }
            if (argc == 2) {
                bool ok = true;
                for (const Algo& a : kExact) {
                    ok = check_one(a.name) && ok;
                }
                for (const Algo& a : kApprox) {
                    ok = check_one(a.name) && ok;
                }
                return ok ? 0 : 1;
            }
        } else if (cmd == "run" && argc >= 3 && argc % 2 == 1) {
            std::string pattern = "random";
            std::size_t size = 100000;
            double eps = 0.05;
            double delta = 0.05;
            std::uint64_t seed = 1;
            std::size_t repeats = 5;
            for (int i = 3; i < argc; i += 2) {
                const std::string_view flag = argv[i];
                const std::string val = argv[i + 1];
                if (flag == "--pattern") {
                    pattern = val;
                } else if (flag == "--size") {
                    size = static_cast<std::size_t>(std::stoull(val));
                } else if (flag == "--eps") {
                    eps = std::stod(val);
                } else if (flag == "--delta") {
                    delta = std::stod(val);
                } else if (flag == "--seed") {
                    seed = static_cast<std::uint64_t>(std::stoull(val));
                } else if (flag == "--repeats") {
                    repeats = static_cast<std::size_t>(std::stoull(val));
                } else {
                    throw std::invalid_argument("Unknown flag: " + std::string(flag));
                }
            }
            SamplePattern pat = SamplePattern::Random;
            bool found = false;
            for (const auto& entry : kPatterns) {
                if (pattern == entry.key) {
                    pat = entry.value;
                    found = true;
                }
            }
            if (!found) {
                throw std::invalid_argument("Unknown pattern: " + pattern);
            }
            const auto data = OrderStatisticBenchmark::make_sample(size, pat, seed);
            const std::string_view name = argv[2];
            std::cout << name << ", " << OrderStatisticBenchmark::pattern_name(pat)
                      << ", n = " << size;
            if (std::any_of(std::begin(kApprox), std::end(kApprox),
                            [&](const Algo& a) { return a.name == name; })) {
                const auto res =
                    rapid_stats::run_approximate(name, data, kQuantiles, eps, delta, seed, repeats);
                std::cout << ", eps = " << num(eps, 2) << "\n  " << num(res.median_ms, 2)
                          << " мс  p95 = " << num(res.p95_error, 4)
                          << "  fail = " << num(res.failure_rate, 2) << '\n';
                return 0;
            }
            if (std::any_of(std::begin(kExact), std::end(kExact),
                            [&](const Algo& a) { return a.name == name; })) {
                const auto res = rapid_stats::run_exact(name, data, kQuantiles, repeats);
                std::cout << "\n  " << num(res.median_ms, 2) << " мс\n";
                return 0;
            }
            throw std::invalid_argument("Unknown algorithm: " + std::string(name));
        }
        std::cerr << "usage: bench_report [check [algo] | run <algo> [--pattern P] [--size N] "
                     "[--eps E] [--delta D] [--seed S] [--repeats R]]\n";
        return 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
