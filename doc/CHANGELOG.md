# Changelog

This document records the change history of DuckDB-stats.

This project follows [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- **Initial port of sqlite3-stats to DuckDB** as a loadable extension built with DuckDB's
  C++ extension API (`ext_funcs.duckdb_extension`, DuckDB v1.5.6).
  All 258 functions of sqlite3-stats are provided; the statistical code is carried over
  unchanged and delegates to statcpp v0.8.0, which follows R's default handling of
  missing values.
- The window functions are implemented with DuckDB's custom window callbacks: the result is
  computed once per partition and returned per row. They are called with
  `OVER (ORDER BY ...)` and support `PARTITION BY`.
- **SQL conventions for `NULL`**, the same as sqlite3-stats:
  - aggregates skip `NULL` rows (two-column and group-column functions skip a row in which
    any column is `NULL`), and return `NULL` for no rows or a NaN / Inf result;
  - a scalar function returns `NULL` when any argument is `NULL`; an omitted optional
    argument still takes its default;
  - a `NULL` parameter makes an aggregate return `NULL` and a window function return `NULL`
    on every row, as SQL's `lag(v, NULL)` does.
- **NaN in the data** is a value distinct from `NULL` in DuckDB. It is passed to statcpp,
  which handles it as R handles `NA`: descriptive statistics and correlations give `NULL`,
  tests and models drop the NaN rows, and quantile- and order-based functions raise
  "data contains NaN".
- `doc/nan_notes.md` / `doc/nan_notes-ja.md`: how `NULL`, NaN and Inf are handled, by kind
  of function.
- Google Test suite (486 tests) and the integration runner `a.out` (266 demos). The suite
  includes the tests of sqlite3-stats, value tests for the rolling family, `stat_moving_avg`
  and `stat_lag`, and tests for the `NULL`, NaN and Inf rules above.
- On Linux, DuckDB is linked statically into the extension, as DuckDB's own Linux extensions are,
  because the official duckdb CLI for Linux exports no symbols. The extension loads into the
  official CLI v1.5.6 on Ubuntu 24.04.
- `tests/sample/`: a 100-row sample database and seven queries that can be run as they are.
- **Documentation site**: the `Deploy Docs` workflow builds `doc/` with MkDocs
  (`mkdocs build --strict`) on every push to `main` and publishes it to
  <https://mitsuruk.github.io/DuckDB-stats/>. It can also be started by hand.

### Changed (compared with sqlite3-stats)

- **`stat_bonferroni(p, m)` is renamed `stat_bonferroni_scalar(p, m)`.** DuckDB cannot give a
  scalar function the name of the window function `stat_bonferroni(p)`. The function count is
  259.
- Window functions take `OVER (ORDER BY id)` instead of the full-partition frame. `OVER ()`,
  a full-partition frame and a call without `OVER` raise an error instead of returning a
  wrong value.
- An Inf result of a window function is returned as `NULL`, as for the aggregates
  (sqlite3-stats returns Inf).
- Scalar functions registered with a variable argument count are registered with one overload
  per accepted count; a wrong count is a binder error.
- Return types are `DOUBLE`, `BIGINT` and `VARCHAR` (JSON results are `VARCHAR`).
- The `_rand` scalar functions are `VOLATILE`, so DuckDB does not constant-fold them.
- Windows (MSVC) is not supported.

### Fixed (defects of earlier sqlite3-stats and statcpp versions)

- **Rolling family** (`stat_rolling_mean` / `std` / `min` / `max` / `sum`): row *i* held the
  window *starting* at row *i* and the last rows were `NULL`, contrary to the documentation.
  Row *i* now holds the trailing window ending at row *i*, and any window containing a `NULL`
  is `NULL`.
- **`stat_rolling_min` / `stat_rolling_max`** ignored a `NULL` unless it was the first value of
  the window. They now return `NULL` for such a window, like the rest of the family.
- **`stat_moving_avg`**: one `NULL` made every later row `NULL`. It now uses the same trailing
  window and equals `stat_rolling_mean`, also for windows that contain an Inf (since
  statcpp 0.8.0; see below).
- **`stat_fillna_median`** filled with the lower of the two middle values (40 instead of 45 for
  an even count); it now fills with the median.
- **`stat_lag`** returned each row's own value and `NULL`ed the last *k* rows. It now returns the
  value *k* rows earlier, matching SQL's `lag()`.
- A `NULL` parameter or scalar argument was read as 0, or replaced by the default. It now
  gives `NULL`.
- Documentation: two examples queried a table without `FROM`, several examples called window
  functions without `OVER`, and nine return types in the function list were wrong
  (`stat_odds_ratio`, `stat_relative_risk`, `stat_risk_difference` return JSON text;
  `stat_binomial_coef` returns a double; the `stat_n_*` sample-size functions return integers).
- Integration runner: demos [123] and [125] queried columns that do not exist and always failed;
  they now use a small categorical table.
- **statcpp v0.5.1** fixes out-of-bounds reads, undefined behaviour and a
  hang. Results for valid arguments are unchanged. Arguments that used to give
  undefined results now raise an SQL error:
  - `stat_bin_width()` with Inf in the data. A finite range too wide for a
    double is now binned correctly;
  - `stat_n_t1()`, `stat_n_t2()`, `stat_n_prop()`, `stat_n_moe_prop()` and
    `stat_n_moe_mean()` when the sample size cannot be represented, for
    example for an effect size or margin of error close to 0;
  - `stat_poisson_quantile()` and `stat_nbinom_quantile()` with an infinite
    parameter.

  `stat_duniform_pmf()`, `stat_duniform_cdf()` and `stat_duniform_quantile()`
  now give correct results when `b - a` overflows a 64-bit integer, and
  `stat_beta_rand()` no longer hangs for extremely small shape parameters.
- **Integer results above INT64_MAX turned negative**: `stat_n_t1()`,
  `stat_n_t2()`, `stat_n_prop()`, `stat_n_moe_prop()`, `stat_n_moe_mean()`,
  `stat_poisson_quantile()`, `stat_geometric_quantile()` and
  `stat_nbinom_quantile()` cast statcpp's unsigned result straight to a signed
  64-bit integer, so a result above 9223372036854775807 came back negative
  (for example `stat_n_moe_mean(1.0, 1.767e9, 0.95)`). Such a result now raises
  an SQL error. The same applies to the draws of `stat_poisson_rand()`,
  `stat_geometric_rand()` and `stat_nbinom_rand()`: statcpp limits their mean
  to below 2^63, but a single draw can exceed INT64_MAX (about half of the
  draws of `stat_poisson_rand(9.2233720368e18)` came back negative).
- **statcpp v0.8.0** takes in the statistical corrections of statcpp 0.6.0,
  0.7.0 and 0.8.0. No source change was needed in this extension. Most results
  differ only in the last digits; the following change for the arguments shown
  (checked against R where R defines the value):
  - **New SQL errors.** `stat_shapiro_wilk()` and `stat_ks_test()` on data
    containing `Inf` or `-Inf`; they used to report such data as normal
    (W = 1, p = 1 and D = 0, p = 1). `stat_poisson_cdf()`,
    `stat_poisson_quantile()` and the gamma and chi-square CDF and quantile
    for a mean or shape of about 2^53 or more, near the mean; they used to
    return `NULL` or an unchecked value (`stat_poisson_quantile(0.5, 1e17)`).
    Data with zero variance up to rounding, as R's `t.test()` decides:
    `stat_t_test()` and `stat_t_test_paired()` (`{0.1, 0.1, 0.1}` gave
    t = 1.0e16, p = 0), `stat_population_skewness()` (gave -1),
    `stat_pearson_r()` and `stat_permutation_corr()` with a constant column
    (gave 0 and p = 0.000999). `stat_kendall_tau()` when every value of a
    column is tied (gave 0). `stat_poisson_rand()`, `stat_geometric_rand()`
    and `stat_nbinom_rand()` when the mean is 2^63 or more (gave -1), and
    `stat_nbinom_rand()` with `r = Inf` and `stat_binomial_rand()` with
    n above 2^53, which never returned.
  - **NaN parameters (DuckDB only).** NaN reaches statcpp as a value, unlike
    `NULL`. A NaN distribution parameter gives `NULL`
    (`stat_uniform_cdf(5, 'nan'::DOUBLE, 1)`, formerly 1), and a NaN
    confidence level is an SQL error in `stat_ci_prop_diff()`,
    `stat_moe_prop()` and `stat_moe_prop_worst()` (formerly `NULL`).
  - **`stat_tukey_hsd()`**: the studentized range quantile is accurate for
    many groups, so the intervals and decisions match R's `TukeyHSD()` (an
    example with 20 groups of 51 values: 49 significant pairs, formerly 0).
  - **`stat_rolling_mean()` / `stat_rolling_sum()`**: only the windows
    containing an `Inf` are `NULL`, as for `stat_moving_avg()`. Every later
    window used to be `NULL`.
  - **`stat_bin_freq()`**: bin sizes differ by at most one (10 values in
    3 bins: 4 3 3, formerly 4 4 2; 9 values in 4 bins: 3 2 2 2, formerly
    3 3 3 0). The larger bins are spread out, so the result is not always
    DuckDB's `ntile()`: 10 values in 4 bins give 3 2 3 2, `ntile(4)` 3 3 2 2.
  - **`stat_percentile()` / `stat_quartile()`**: a position exactly on an order
    statistic next to an `Inf` returns that value (`{1, 2, Inf}`: median 2,
    formerly `NULL`).
  - **`stat_kendall_tau()`**: two equal infinite values count as a tie (0.9487
    instead of 0.8 for `x = {1, 2, 3, Inf, Inf}`, `y = 1..5`).
  - **`stat_weighted_mean()`**: a term with zero weight is left out, even when
    its value is infinite (`{Inf, 1, 2}` with weights `{0, 1, 1}`: 1.5,
    formerly `NULL`).
  - **`stat_weighted_median()` / `stat_weighted_percentile()`**: a cumulative
    weight of exactly one half gives the mean of the two middle values
    (`{1, 2, 3, 4}` with weights `{0.3, 0.4, 0.4, 0.3}`: 2.5, formerly 3), and
    a value with zero weight takes no part (`{1, 2, 3}` with weights
    `{1, 0, 1}`, p = 0.5: 2, formerly 1.5).
  - **`stat_shapiro_wilk()`**: n <= 5 matches R's `shapiro.test()`
    (`{1, 2, 3, 4, 12}`: W = 0.7868, p = 0.0630, formerly W = 0.7714,
    p = 0.0464).
  - **`stat_pearson_r()`**: values near 1e100 no longer underflow to 0.
  - **`stat_levene()`**: without spread within any group, F is infinite and
    the result is `"statistic": null`, `"p_value": 0` (formerly F = 0, p = 1).
  - **`stat_minkowski_dist()`**: `p = 'inf'::DOUBLE` gives the Chebyshev
    distance. It used to return 1 for any input.
  - **`stat_wilcoxon()`**: a statistic exactly at its null mean gives p = 1
    (`val` 1-10 against 5.5: formerly 0.959).
  - **`stat_ks_test()`**: for n > 100 the p-value scales D by (n / 100)^0.49,
    as Dallal and Wilkinson prescribe; the p-values of large samples used to be
    too small.
  - **Quantiles**: `stat_t_quantile()` keeps its relative accuracy in the tails
    (`stat_t_quantile(1e-12, 10)`: -40.532, formerly -26.33);
    `stat_nbinom_quantile(0.001, 10, 10 / (10 + 1e7))` gives 2960517 (formerly
    1227822); `stat_geometric_quantile(0.5, 5e-20)` raises the INT64_MAX error
    instead of returning 0. A probability exactly at a step of a discrete CDF
    gives the smallest k with CDF(k) >= p, as R does
    (`stat_binomial_quantile(0.5, 7, 0.5)`: 3, formerly 4; likewise
    `stat_poisson_quantile()` and `stat_geometric_quantile()`). The tails of
    `stat_beta_quantile()` and `stat_f_quantile()` are accurate
    (`stat_f_quantile(0.99, 1, 0.1)`: 2.699e38, formerly 9.56e14).
  - **CDFs and exact tests**: `stat_poisson_cdf(0, 50)` gives 1.93e-22
    (formerly 0); the binomial and gamma CDFs with shapes of about 1e4 or more
    are accurate (`stat_binomial_cdf(5000000, 10000000, 0.5)`: 0.50012614,
    formerly 0.4726; R gives 0.50012616, a relative difference of 3e-8);
    `stat_fisher_exact(100, 0, 0, 100)` gives p = 2.2e-59 (formerly 9.3e-11).

  The 266 integration demos produce the same output apart from the functions
  that draw random numbers, `stat_wilcoxon()` and `stat_bin_freq()` above, and
  relative differences of 3e-9 or less (23 lines). Google Test: 486 cases. Two
  existing tests were updated (the rolling window after an `Inf`, and the
  INT64_MAX error now checked with `stat_geometric_quantile()`), 30 new ones
  cover the changes above, and two cover the random draws above INT64_MAX.
- **statcpp v0.8.1** fixes `stat_geometric_rand()` on Linux. statcpp 0.8.0 drew
  it with `std::geometric_distribution`, which GCC's standard library (libstdc++)
  computes from `log(1.0 - p)`; for p below about 1.1e-16 that is 0, so every
  draw was undefined behaviour. On the x86-64 CI
  `stat_geometric_rand(2.2e-18)` raised "result is too large for a 64-bit signed
  integer", and near p = 1e-16 the mean was 10% low. macOS (libc++) was not
  affected. statcpp 0.8.1 draws by inversion with `log1p(-p)`, so the draws of
  `stat_geometric_rand()` differ from before on every platform. No source change
  was needed in this extension; the existing test
  `RandDrawBelowInt64MaxIsReturned` caught the failure.
  statcpp 0.8.1 also stops `stat_nbinom_rand()` from never returning under
  libstdc++: near its limit (`stat_nbinom_rand(1, 1.087e-19)`) the gamma draw
  that is the Poisson mean exceeded 2^64 with probability 13%, and
  `std::poisson_distribution` then looped forever. Such a draw now raises
  "result is too large to represent"; draws for ordinary parameters are
  unchanged. The test `RandDrawAboveInt64MaxRaisesSqlError` passed on the CI
  only because an INT64_MAX error came first; it hung when sqlite3-stats was
  built with g++-16.

### Documentation

- **Tested environments** (`README.md` / `README-ja.md`): The macOS and Ubuntu
  entries now give the full compiler versions, Apple clang 21.0.0
  (clang-2100.4.1.1) and Ubuntu 24.04 g++-13 13.3.0 (previously GCC 13.2 / 13.3).
- **Acknowledgments** (`README.md` / `README-ja.md`): Rewrote the description of
  AI use. It now names Claude Code for VS Code Opus 5.5 Medium and OpenAI
  ChatGPT 6.2 Sol and lists what they were used for, replacing the Claude Code
  for VS Code entry. The statcpp entry is kept.
