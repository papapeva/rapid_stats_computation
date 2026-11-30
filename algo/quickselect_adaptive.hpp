#pragma once

#include "order_statistic_algorithm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace rapid_stats {

/*
 * QuickselectAdaptive: детерминированный точный выбор.
 * Края — через минимумы/максимумы, центр — через медиану девяток (ninthers).
 * Несколько рангов обрабатываются по возрастанию.
 */
template <typename Container>
class QuickselectAdaptive : public ExactOrderStatisticAlgorithm<Container> {
public:
    using Base = ExactOrderStatisticAlgorithm<Container>;
    using iterator = typename Base::iterator;
    using value_type = typename std::iterator_traits<iterator>::value_type;
    using difference_type = typename std::iterator_traits<iterator>::difference_type;

    static_assert(std::is_arithmetic_v<value_type> &&
                      !std::is_same_v<std::remove_cv_t<value_type>, bool>,
                  "QuickselectAdaptive requires an arithmetic value type");

    static_assert(std::is_base_of_v<std::random_access_iterator_tag,
                                    typename std::iterator_traits<iterator>::iterator_category>,
                  "QuickselectAdaptive requires random-access iterators");

    std::vector<iterator> sort(Container& data, const std::vector<std::size_t>& ranks) override {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: data — контейнер, ranks — ранги от 1 до n (в любом порядке, с повторами).
         * Возвращает: итераторы на элементы в порядке ranks.
         */
        partitions_ = 0;
        comparisons_ = 0;

        if (data.empty()) {
            throw std::invalid_argument("Array must not be empty");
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

        std::vector<std::size_t> order;
        order.reserve(ranks.size());
        for (const std::size_t rank : ranks) {
            if (rank == 0 || rank > n) {
                throw std::out_of_range("Rank must be in range [1, n]");
            }
            order.push_back(rank - 1); // 0-based
        }
        std::sort(order.begin(), order.end());
        order.erase(std::unique(order.begin(), order.end()), order.end());

        // Ранги по возрастанию: всё левее найденной позиции уже <= неё,
        // поэтому следующий поиск идёт только правее.
        std::size_t lo = 0;
        for (const std::size_t rank : order) {
            select_range(begin, lo, n - 1, rank);
            lo = rank + 1;
        }

        std::vector<iterator> result;
        result.reserve(ranks.size());
        for (const std::size_t rank : ranks) {
            result.push_back(begin + static_cast<difference_type>(rank - 1));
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
    std::uint64_t partitions_ = 0;
    std::uint64_t comparisons_ = 0;

    static value_type& at(iterator a, std::size_t i) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива, i — индекс элемента.
         * Возвращает: ссылку на элемент с индексом i.
         */
        return a[static_cast<difference_type>(i)];
    }

    static iterator off(iterator a, std::size_t i) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива, i — смещение от начала.
         * Возвращает: итератор на элемент со смещением i.
         */
        return a + static_cast<difference_type>(i);
    }

    static void swap_at(iterator a, std::size_t i, std::size_t j) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива, i, j — индексы элементов.
         * Возвращает: ничего; меняет местами элементы с индексами i и j.
         */
        std::swap(at(a, i), at(a, j));
    }

    bool less(const value_type& lhs, const value_type& rhs) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: lhs, rhs — значения.
         * Возвращает: истину, если lhs < rhs.
         */
        ++comparisons_;
        return lhs < rhs;
    }

    std::size_t median_index(iterator a, std::size_t i, std::size_t j, std::size_t k) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива, i, j, k — три индекса.
         * Возвращает: индекс медианного по значению из трёх элементов.
         */
        const value_type x = at(a, i);
        const value_type y = at(a, j);
        const value_type z = at(a, k);
        if (less(x, y)) {
            if (less(y, z)) {
                return j;
            }
            return less(x, z) ? k : i;
        }
        if (less(x, z)) {
            return i;
        }
        return less(y, z) ? k : j;
    }

    std::size_t expand_partition(iterator a, std::size_t first, std::size_t lo, std::size_t pv,
                                 std::size_t hi, std::size_t last) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива; first, last — внешний отрезок; lo, hi — уже разбитый внутренний отрезок; pv — позиция опоры внутри [lo, hi].
         * Возвращает: новую позицию опоры во всём отрезке [first, last].
         */
        const value_type v = at(a, pv);
        std::uint64_t cmp = 0;

        // Фаза 1: обмен ошибочно стоящих элементов слева и справа.
        std::size_t i = first;
        std::size_t j = last + 1; // непросмотренная правая часть: [hi + 1, j)
        for (;;) {
            while (i < lo) {
                ++cmp;
                if (!(at(a, i) < v)) {
                    break;
                }
                ++i;
            }
            while (j > hi + 1) {
                ++cmp;
                if (!(v < at(a, j - 1))) {
                    break;
                }
                --j;
            }
            if (i == lo || j == hi + 1) {
                break;
            }
            swap_at(a, i, j - 1);
            ++i;
            --j;
        }

        // Фаза 2: одна из сторон исчерпана, остаток другой стороны переносим
        // через блок вокруг опоры.
        if (i < lo) {
            // Остался непросмотренный левый кусок [i, lo): уводим в правую часть
            // всё, что больше опоры (равные чередуем).
            bool flip = false;
            std::size_t store = i;
            for (std::size_t idx = i; idx < lo; ++idx) {
                const value_type x = at(a, idx);
                ++cmp;
                bool goes_left;
                if (x < v) {
                    goes_left = true;
                } else {
                    ++cmp;
                    if (v < x) {
                        goes_left = false;
                    } else {
                        flip = !flip;
                        goes_left = flip;
                    }
                }
                if (goes_left) {
                    if (store != idx)
                        swap_at(a, store, idx);
                    ++store;
                }
            }
            // [store, lo) — элементы для правой стороны, [lo, pv) — левый блок.
            const std::size_t moved = lo - store;
            if (moved != 0) {
                const std::size_t below = pv - lo;
                if (moved <= below) {
                    std::swap_ranges(off(a, store), off(a, lo), off(a, pv - moved));
                } else {
                    std::swap_ranges(off(a, lo), off(a, pv), off(a, store));
                }
                swap_at(a, pv, pv - moved);
                pv -= moved;
            }
        } else if (j > hi + 1) {
            // Остался непросмотренный правый кусок [hi + 1, j): уводим в левую часть
            // всё, что меньше опоры (равные чередуем).
            bool flip = false;
            std::size_t store = j - 1;
            for (std::size_t idx = j - 1; idx > hi; --idx) {
                const value_type x = at(a, idx);
                ++cmp;
                bool goes_right;
                if (v < x) {
                    goes_right = true;
                } else {
                    ++cmp;
                    if (x < v) {
                        goes_right = false;
                    } else {
                        flip = !flip;
                        goes_right = flip;
                    }
                }
                if (goes_right) {
                    if (store != idx)
                        swap_at(a, store, idx);
                    --store;
                }
            }
            // [hi + 1, store] — элементы для левой стороны, (pv, hi] — правый блок.
            const std::size_t moved = store - hi;
            if (moved != 0) {
                const std::size_t above = hi - pv;
                if (moved <= above) {
                    std::swap_ranges(off(a, hi + 1), off(a, hi + 1 + moved), off(a, pv + 1));
                } else {
                    std::swap_ranges(off(a, pv + 1), off(a, hi + 1),
                                     off(a, hi + 1 + moved - above));
                }
                swap_at(a, pv, pv + moved);
                pv += moved;
            }
        }

        ++partitions_;
        comparisons_ += cmp;
        return pv;
    }

    std::size_t median_of_minima(iterator a, std::size_t lo, std::size_t hi, std::size_t r) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива, lo, hi — границы, r — ранг внутри части (r <= s/6).
         * Возвращает: позицию опоры; опора — медиана минимумов 2r групп.
         */
        const std::size_t s = hi - lo + 1;
        const std::size_t subset = 2 * r;
        const std::size_t gap = (s - subset) / subset; // >= 2
        const std::size_t sb = hi - subset + 1;        // начало блока минимумов

        for (std::size_t g = 0; g < subset; ++g) {
            const std::size_t from = lo + g * gap;
            std::size_t best = from;
            for (std::size_t x = from + 1; x < from + gap; ++x) {
                if (less(at(a, x), at(a, best))) {
                    best = x;
                }
            }
            swap_at(a, sb + g, best);
        }

        const std::size_t pv = sb + r;
        select_range(a, sb, hi, pv);
        return expand_partition(a, lo, sb, pv, hi, hi);
    }

    std::size_t median_of_maxima(iterator a, std::size_t lo, std::size_t hi, std::size_t r) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива, lo, hi — границы, r — ранг внутри части (r/5 >= s-r).
         * Возвращает: позицию опоры; опора — медиана максимумов 2t групп.
         */
        const std::size_t s = hi - lo + 1;
        const std::size_t t = s - 1 - r; // ранг от правого края
        const std::size_t subset = 2 * t;
        const std::size_t gap = (s - subset) / subset; // >= 2
        const std::size_t base = lo + subset;          // начало области групп

        for (std::size_t g = 0; g < subset; ++g) {
            const std::size_t from = base + g * gap;
            std::size_t best = from;
            for (std::size_t x = from + 1; x < from + gap; ++x) {
                if (less(at(a, best), at(a, x))) {
                    best = x;
                }
            }
            swap_at(a, lo + g, best);
        }

        const std::size_t pv = lo + t;
        select_range(a, lo, lo + subset - 1, pv);
        return expand_partition(a, lo, lo, pv, lo + subset - 1, hi);
    }

    std::size_t median_of_ninthers(iterator a, std::size_t lo, std::size_t hi) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива, lo, hi — границы (s >= 17).
         * Возвращает: позицию опоры; опора — медиана ninthers из m девяток.
         */
        const std::size_t s = hi - lo + 1;
        const std::size_t m = s <= 1024 ? s / 12 : (s <= 131072 ? s / 64 : s / 1024);
        const std::size_t c = lo + (s - m) / 2; // начало блока выборки [c, c + m)
        const std::size_t zl = (c - lo) / 4;    // шаг по левой зоне, zl >= m
        const std::size_t rs = c + m;           // начало правой зоны
        const std::size_t zr = (hi - rs + 1) / 4;

        for (std::size_t g = 0; g < m; ++g) {
            const std::size_t slot = c + g;
            const std::size_t l0 = lo + g;
            const std::size_t r0 = rs + g;
            const std::size_t m1 = median_index(a, l0, l0 + zl, l0 + 2 * zl);
            const std::size_t m2 = median_index(a, l0 + 3 * zl, slot, r0);
            const std::size_t m3 = median_index(a, r0 + zr, r0 + 2 * zr, r0 + 3 * zr);
            const std::size_t best = median_index(a, m1, m2, m3);
            if (best != slot)
                swap_at(a, best, slot);
        }

        const std::size_t pv = c + m / 2;
        select_range(a, c, c + m - 1, pv);
        return expand_partition(a, lo, c, pv, c + m - 1, hi);
    }

    void select_range(iterator a, std::size_t lo, std::size_t hi, std::size_t k) {
        /*
         * Автор: Tatiana Pechnikova
         * Принимает: a — начало массива, lo, hi — границы части (включительно), k — искомая нулевая позиция, lo <= k <= hi.
         * Возвращает: ничего; элемент ранга k стоит на позиции k, слева от него всё <=, справа >=.
         */
        while (true) {
            const std::size_t s = hi - lo + 1;
            const std::size_t r = k - lo;

            if (s <= 16) {
                std::sort(off(a, lo), off(a, hi + 1),
                          [this](const value_type& lhs, const value_type& rhs) {
                              /*
                               * Автор: Tatiana Pechnikova
                               * Принимает: lhs, rhs.
                               * Возвращает: истину, если lhs < rhs.
                               */
                              return less(lhs, rhs);
                          });
                return;
            }
            if (r == 0) {
                std::size_t min_index = lo;
                for (std::size_t i = lo + 1; i <= hi; ++i) {
                    if (less(at(a, i), at(a, min_index))) {
                        min_index = i;
                    }
                }
                std::iter_swap(off(a, lo), off(a, min_index));
                return;
            }
            if (r == s - 1) {
                std::size_t max_index = lo;
                for (std::size_t i = lo + 1; i <= hi; ++i) {
                    if (less(at(a, max_index), at(a, i))) {
                        max_index = i;
                    }
                }
                std::iter_swap(off(a, hi), off(a, max_index));
                return;
            }

            std::size_t p;
            if (r <= s / 6) {
                p = median_of_minima(a, lo, hi, r);
            } else if (r / 5 >= s - r) {
                p = median_of_maxima(a, lo, hi, r);
            } else {
                p = median_of_ninthers(a, lo, hi);
            }

            if (k == p) {
                return;
            }
            if (k < p) {
                hi = p - 1;
            } else {
                lo = p + 1;
            }
        }
    }
};

} // namespace rapid_stats