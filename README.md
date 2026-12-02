# Быстрое вычисление порядковых статистик

Учебный проект на C++17: поиск порядковых статистик.

Порядковая статистика ранга `k` — элемент, который стоял бы на позиции `k`, если упорядочить выборку. Ранг с единицы: `k = 1` — минимум, `k = n` — максимум, индекс в контейнере — `k - 1`.

Код алгоритмов — каталог `algo/`. Базовые классы — `algo/order_statistic_algorithm.hpp`. Конкретный алгоритм наследуется от `rapid_stats::ExactOrderStatisticAlgorithm` или `rapid_stats::ApproximateOrderStatisticAlgorithm` и переопределяет `sort`. Сборка — `CMakeLists.txt`.

```text
algo/order_statistic_algorithm.hpp  базовые классы
algo/order_statistic_checker.hpp    выборка и проверка алгоритма
algo/approx_median.hpp              приближённая медиана
algo/floyd_rivest.hpp               точный Floyd–Rivest
algo/random_sampling.hpp            приближённая случайная выборка
bench/order_statistic_benchmark.hpp замер времени и ошибки ранга
bench/algorithm_catalog.hpp         запуск одного алгоритма по имени
bench/bench_report.cpp              таблица, графики и короткие примеры
check_function_comments.py          комментарий в теле функции
CMakeLists.txt                      сборка
AGENTS.md                           правила для агентов
README.md                           эта инструкция
.clang-format                       стиль кода
.clang-tidy                         статический анализ
.github/workflows/ci.yml            проверка pull request на GitHub
```

## Клонирование

```text
git clone git@github.com:papapeva/rapid_stats_computation.git
cd rapid_stats_computation
```

## Ветки

В `master` напрямую не пушат: изменение попадает туда только через pull request и ревью.

Имя ветки строго такое: `<номер задачи>/<краткое название>`. Номер задачи — код из трекера, название короткое, латиницей, слова через `_`. Пример: `QUI-1/structure_was_built`.

```text
git checkout master
git pull
git checkout -b QUI-1/structure_was_built
```

Дальше коммиты делаются в этой ветке. Когда работа готова:

```text
git push -u origin QUI-1/structure_was_built
```

На GitHub открой pull request в `master`. Заголовок pull request строго начинается с номера задачи: `QUI-1 | example_title`. CI отклонит другой формат. После замечаний дописывай коммиты в ту же ветку и снова пушь её.

## Требования

- CMake 3.20 или новее
- компилятор C++17
- `clang-format` 18 и `clang-tidy` для линтеров

Внешних библиотек нет.

## Сборка

```text
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

## Линтеры

```text
cmake --build build --target format
cmake --build build --target format-check
cmake --build build --target tidy
```

`format` переписывает исходники. `format-check` только проверяет стиль. `tidy` гоняет clang-tidy и проверяет комментарий в теле каждой функции из `algo/order_statistic_algorithm.hpp`.

Первая строка внутри функции — многострочный комментарий. Сначала автор этой функции, затем что она принимает и что возвращает:

```cpp
void example(int value) {
    /*
     * Автор: Имя Фамилия
     * Принимает: value — смысл аргумента.
     * Возвращает: смысл результата.
     */
}
```

У объявления без тела (`= default`, `= delete`, `= 0`) такой строки нет, комментарий там не требуется.

`clang-format` должен быть версии 18, иначе проверка стиля разойдётся с CI:

```text
pip install clang-format==18.1.8
```

## Реализованные алгоритмы

### Где находится полный код

Публичные заголовки подключают реализации из `algo/detail/`. Эти файлы входят в
репозиторий и pull request; отдельной загрузки или внешней библиотеки не требуется.

| Алгоритм | Публичный класс | Полная реализация |
|---|---|---|
| BFPRT | [bfprt.hpp](algo/bfprt.hpp) | [bfprt_impl.hpp](algo/detail/bfprt_impl.hpp): группы по пять, рекурсивная медиана медиан, трёхстороннее разбиение |
| Radix Select | [radix_select.hpp](algo/radix_select.hpp) | [radix_impl.hpp](algo/detail/radix_impl.hpp): ключи, общее MSD-разбиение и совместный выбор рангов |
| Partial Quicksort | [partial_quicksort.hpp](algo/partial_quicksort.hpp) | [partial_quicksort_impl.hpp](algo/detail/partial_quicksort_impl.hpp): случайная опора, разбиение и сортировка префикса |

Добавлены три семейства ранее проверенных алгоритмов. Все классы наследуются от
`ExactOrderStatisticAlgorithm<Container>` и используют **ранги с единицы**, как базовый интерфейс.
Конкретные реализации принимают обычный изменяемый `std::vector<T>` со стандартным аллокатором.
Массив передаётся в `sort(data, ranks)`; один объект можно использовать для разных массивов.

| Заголовок | Класс | Поведение |
|---|---|---|
| `algo/bfprt.hpp` | `rapid_stats::BfprtAlgorithm` | Медиана медиан, группы по пять, трёхстороннее разбиение |
| `algo/radix_select.hpp` | `rapid_stats::RadixSelectAlgorithm` | Выбор по байтам без полной сортировки |
| `algo/partial_quicksort.hpp` | `rapid_stats::PartialQuicksortAlgorithm` | Сортировка минимального префикса, покрывающего запрошенные ранги |

`sort(data, ranks)` возвращает итераторы в том же порядке, что и `ranks`. Повторяющиеся ранги
допустимы. Пустой запрос ничего не меняет, в том числе на пустом массиве. Недопустимый
ранг вызывает `std::out_of_range` до перестановок. Неконечные вещественные значения
отклоняются при непустом запросе; нули обоих знаков считаются равными.

```cpp
#include "algo/bfprt.hpp"

std::vector<std::int64_t> data{9, -1, 5, 3, -7, 3, 8};
rapid_stats::BfprtAlgorithm<std::vector<std::int64_t>> algorithm;
auto result = algorithm.sort(data, {4, 1, 4});
// *result[0] == 3, *result[1] == -7, *result[2] == 3.
```

Итераторы предназначены для чтения результатов после завершения текущего вызова.
Новый вызов или изменение массива может переставить элементы под ранее полученными итераторами.
Все три алгоритма возвращают `begin()+(rank-1)`. Даже равные значения разных рангов
имеют разные позиции; одинаковый повторный ранг возвращает тот же итератор.
Radix Select обрабатывает все ранги совместно: сначала распределяет диапазон по
старшему байту, затем уточняет только корзины с запросами. Ненужные корзины не
сортируются по младшим байтам. При запросе всех рангов весь массив неизбежно
становится отсортированным, но отдельного алгоритма полной сортировки в этом PR нет.

Для Partial Quicksort также доступен `sort_prefix(data, m)`, где `m` — **количество**, от 0 до n.
`m=0` ничего не меняет; `m=n` полностью сортирует массив. После вызова первые m элементов
совпадают с префиксом отсортированной копии, хвост не содержит значений меньше `data[m-1]`.

BFPRT и Partial Quicksort поддерживают обычные числовые типы, кроме bool.
Radix Select поддерживает `std::int64_t`, `std::uint64_t` и конечные IEEE 754 binary64
`double`. Ключи учитывают знак; для double биты извлекаются через memcpy, без нарушения алиасности.

### Сложность

- BFPRT: O(n) в худшем случае для одного ранга. Несколько уникальных рангов выбираются
  по возрастанию на оставшемся суффиксе, чтобы не менять ранее установленную статистику.
- Radix Select: q запросов сортируются и дедуплицируются за O(q log q).
  На каждом из максимум 8 уровней диапазоны не пересекаются: не более n элементов
  учитываются в гистограммах и не более n шагов распределения. Для B обработанных
  диапазонов время O(q log q + 8(n+q) + 256B); B <= 8n, поэтому при фиксированной
  ширине ключа это O(n + q log q). Это не q отдельных выборов по всему массиву.
  Дополнительная память O(q + 8*256): позиции запросов и фиксированные таблицы
  на стеке глубиной не более 8. Массив данных не копируется. Для одного ранга — O(n)
  времени и O(256) памяти при фиксированной ширине ключа.
- Partial Quicksort: ожидаемое O(n+m log m), худшее O(n²), стек O(log n), где
  m=max(ranks). Случайный pivot и трёхстороннее разбиение; seed по умолчанию 20261105.

Оценки памяти не включают обязательный вектор возвращаемых итераторов.
Внутренние ядра находятся в `algo/detail/`; их собственная индексация адаптирована
к публичным рангам с единицы. Вызывайте публичные классы, а не функции из `detail`.

### Проверка реализации

`bench/bench_exact_algorithms.cpp` гоняет BFPRT, Radix Select и Partial Quicksort
через `OrderStatisticBenchmark` и сверяет ответы с `std::nth_element` на той же выборке.
Один набор долей уходит в `sort` одним вызовом. `ctest` запускает этот бенчмарк.

```text
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
cmake --build build --target format-check
cmake --build build --target tidy
```

Проверяются виды выборок бенчмарка: случайная, монотонная, почти отсортированная,
с повторами, весь `int64`, общие старшие байты и различие только в младшем байте.
Отдельно прогоняются один квантиль `0.75` и пустой запрос. Сравнение идёт по значениям
последнего запуска. CI запускает Debug с AddressSanitizer/UndefinedBehaviorSanitizer
и Release. Для GCC/Clang санитайзеры включаются параметром `-DRAPID_STATS_SANITIZERS=ON`.

## Как тестировать алгоритм

`rapid_stats::OrderStatisticBenchmark` (`bench/order_statistic_benchmark.hpp`) один раз строит выборку `std::vector<std::int64_t>`. На каждый запуск алгоритм получает её копию. Копирование и проверка ранга в замер не входят.

Класс алгоритма наследуется от `ExactOrderStatisticAlgorithm` или `ApproximateOrderStatisticAlgorithm` и переопределяет `sort`. В вызове контейнер — `rapid_stats::BenchmarkSample`. Доли от 0 до 1 бенчмарк переводит в ранги с единицы: `1 + round(доля * (n - 1))`.

```cpp
#include "floyd_rivest.hpp"
#include "order_statistic_benchmark.hpp"

rapid_stats::FloydRivestSelect<rapid_stats::BenchmarkSample> algorithm;
rapid_stats::OrderStatisticBenchmark benchmark(100000, rapid_stats::SamplePattern::Random, 1);
const auto result = benchmark.exact(algorithm, {0, 0.5, 1}, 5);
```

`result.median_ms` — медиана времени, `result.values` — ответы последнего запуска в порядке долей. Сверку с эталоном делает сам прогон: `exact` только измеряет и возвращает значения.

Приближённый алгоритм вызывается так:

```cpp
const auto result = benchmark.approximate(algorithm, {0.5}, 0.05, 0.05, 1, 11);
```

Аргументы после долей: `eps`, `delta`, первое зерно, число запусков. Зёрна идут подряд: `seed`, `seed + 1`, … `result.p95_error` — 95-й процентиль относительной ошибки ранга, `result.failure_rate` — доля запусков, где ошибка больше `eps`.

Вид выборки задаёт `SamplePattern`: `Random`, `Ascending`, `Descending`, `AlmostSorted`, `ManyDuplicates`, `AllEqual`, `TwoValuesBalanced`, `TwoValuesSkewed`, `UpThenDown`, `FullInt64`, `SameHighBytes`, `LowByteOnly`.

Новый прогон — файл в `bench/` и цель в `CMakeLists.txt` по образцу `bench_floyd_rivest`: каталог заголовков `algo/`, связь с `rapid_stats`. Готовые вызовы — `bench/bench_floyd_rivest.cpp` и `bench/bench_exact_algorithms.cpp`.

```text
cmake --build build --target bench_floyd_rivest
./build/bench_floyd_rivest
```

Готовый массив передаётся конструктору `OrderStatisticBenchmark(sample)` или функциям каталога `rapid_stats::run_exact` и `rapid_stats::run_approximate` из `bench/algorithm_catalog.hpp`. Имена: `bfprt`, `radix`, `partial`, `adaptive`, `floyd`, `multiple`, `nth`, `range`, `multiple_range`, `sampling`, `approx_median`.

## Отчёт скоростей

`bench_report` гоняет все алгоритмы на одних и тех же выборках и пишет `report.html` в текущий каталог. В файле таблица медианного времени и графики: для точных алгоритмов время от размера по каждому виду массива, для приближённых на случайном массиве — время от размера, boxplot ошибки ранга, доля неудач и диаграмма «время — точность». Цвет алгоритма на всех графиках один.

В отчёт не входит `ctest`: длины `10^4`, `3·10^4`, `10^5`, `3·10^5`, пять повторов на точку, boxplot — 50 запусков при `n = 10^4`. Квантили всегда `0, 0.01, 0.25, 0.5, 0.75, 0.99, 1`. Для приближённых в таблице `eps = 0.05`, `delta = 0.05`. Точки `10^6` и больше в обычный отчёт не входят.

```text
cmake --build build --target bench_report
./build/bench_report
./build/bench_report run floyd --pattern random --size 100000
./build/bench_report run range --pattern many_duplicates --size 20000 --eps 0.05
./build/bench_report check
./build/bench_report check floyd
```

`run` печатает одну строку: медиана миллисекунд, для приближённого ещё `p95` и доля неудач. `check` гоняет алгоритм на отдельных маленьких примерах: короткий массив, повторы, отрицательные числа, один квантиль `0.75`. Это проверка ответов, не график.

Имена выборок для `--pattern`: `random`, `ascending`, `descending`, `almost_sorted`, `many_duplicates`, `all_equal`, `two_balanced`, `two_skewed`, `up_then_down`, `full_int64`, `same_high_bytes`, `low_byte_only`. Дополнительные флаги: `--size`, `--eps`, `--delta`, `--seed`, `--repeats`.
