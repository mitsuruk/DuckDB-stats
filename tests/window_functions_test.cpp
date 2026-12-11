/**
 * @file window_functions_test.cpp
 * @brief Tests for the window functions (26 functions)
 *
 * Verifies rolling statistics, moving averages, ranking, missing-value imputation,
 * encoding, time-series transforms, outlier detection and robust processing.
 *
 * Note: these functions must be called with OVER (ORDER BY ...) (kOverClause).
 * - Called as a plain aggregate, without OVER, they are rejected with an error
 * - The SQLite version's full-partition frame (ROWS BETWEEN UNBOUNDED PRECEDING
 *   AND UNBOUNDED FOLLOWING) cannot return per-row results in DuckDB
 */

#include "test_helpers.hpp"

#include <algorithm>

/// @brief Fixture for the window function tests
class WindowFunctions : public StatFuncTest {};

/// @brief The standard OVER clause
///
/// The SQLite version used a full-partition frame (ROWS BETWEEN UNBOUNDED
/// PRECEDING AND UNBOUNDED FOLLOWING). DuckDB evaluates such a frame once for the
/// whole partition, so these functions identify the row by the end of its frame
/// instead and need the default frame of OVER (ORDER BY ...).
static const char* kOverClause = " OVER (ORDER BY id)";

// =====================================================================
// 1-5. stat_rolling_mean / std / min / max / sum
// Called as a plain aggregate without OVER, these are rejected with an error:
// DuckDB routes a plain aggregate call and OVER () through the same path, which
// cannot return per-row results (the SQLite version returned the first row's value)
// =====================================================================

/// @brief stat_rolling_mean: calling it as a plain aggregate is rejected with an error
TEST_F(WindowFunctions, RollingMeanAggregateRejected) {
    std::string err = query_error(
        db_, "SELECT stat_rolling_mean(val, 3) FROM ts_data");
    EXPECT_NE(err.find("window function"), std::string::npos) << err;
}

/// @brief stat_rolling_std: calling it as a plain aggregate is rejected with an error
TEST_F(WindowFunctions, RollingStdAggregateRejected) {
    std::string err = query_error(
        db_, "SELECT stat_rolling_std(val, 3) FROM ts_data");
    EXPECT_NE(err.find("window function"), std::string::npos) << err;
}

/// @brief stat_rolling_min: calling it as a plain aggregate is rejected with an error
TEST_F(WindowFunctions, RollingMinAggregateRejected) {
    std::string err = query_error(
        db_, "SELECT stat_rolling_min(val, 3) FROM ts_data");
    EXPECT_NE(err.find("window function"), std::string::npos) << err;
}

/// @brief stat_rolling_max: calling it as a plain aggregate is rejected with an error
TEST_F(WindowFunctions, RollingMaxAggregateRejected) {
    std::string err = query_error(
        db_, "SELECT stat_rolling_max(val, 3) FROM ts_data");
    EXPECT_NE(err.find("window function"), std::string::npos) << err;
}

/// @brief stat_rolling_sum: calling it as a plain aggregate is rejected with an error
TEST_F(WindowFunctions, RollingSumAggregateRejected) {
    std::string err = query_error(
        db_, "SELECT stat_rolling_sum(val, 3) FROM ts_data");
    EXPECT_NE(err.find("window function"), std::string::npos) << err;
}

// ---------------------------------------------------------------------
// Values of the rolling family (added in the DuckDB version)
//
// The SQLite version only checked that these could be called. Its results were
// misaligned (row i held the window starting at i, and the last w-1 rows were
// NULL) and stat_rolling_min / max ignored a NULL unless it opened the window.
// Row i must hold the trailing window i-w+1 .. i, and any window containing a
// NULL must be NULL.
//
// ts_data: 10, 20, NULL, 40, 50, 30, 70, NULL, 90, 100 (window = 3)
//   rows 1-2  : NULL (window not yet full)
//   rows 3-5  : NULL (window contains row 3)
//   row 6     : (40, 50, 30)
//   row 7     : (50, 30, 70)
//   rows 8-10 : NULL (window contains row 8)
// ---------------------------------------------------------------------

/// @brief Run a rolling function with window 3 over ts_data, in id order
static std::vector<double> run_rolling(duckdb::Connection* db, const char* func) {
    std::string sql = "SELECT ";
    sql += func;
    sql += "(val, 3)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    return query_doubles(db, sql.c_str());
}

/// @brief Check rows 6 and 7 against the expected values and every other row is NULL
static void expect_rolling(const std::vector<double>& r, double row6, double row7) {
    ASSERT_EQ(r.size(), 10u);
    for (std::size_t i = 0; i < r.size(); ++i) {
        if (i == 5) {
            EXPECT_NEAR(r[i], row6, 1e-9) << "row 6";
        } else if (i == 6) {
            EXPECT_NEAR(r[i], row7, 1e-9) << "row 7";
        } else {
            EXPECT_TRUE(std::isnan(r[i])) << "row " << (i + 1) << " should be NULL";
        }
    }
}

/// @brief stat_rolling_mean: trailing window, NULL-containing windows are NULL
TEST_F(WindowFunctions, RollingMeanTrailingWindow) {
    expect_rolling(run_rolling(db_, "stat_rolling_mean"), 40.0, 50.0);
}

/// @brief stat_rolling_std: sample standard deviation of the trailing window
TEST_F(WindowFunctions, RollingStdTrailingWindow) {
    expect_rolling(run_rolling(db_, "stat_rolling_std"), 10.0, 20.0);
}

/// @brief stat_rolling_min: a NULL anywhere in the window gives NULL
TEST_F(WindowFunctions, RollingMinTrailingWindow) {
    expect_rolling(run_rolling(db_, "stat_rolling_min"), 30.0, 30.0);
}

/// @brief stat_rolling_max: a NULL anywhere in the window gives NULL
TEST_F(WindowFunctions, RollingMaxTrailingWindow) {
    expect_rolling(run_rolling(db_, "stat_rolling_max"), 50.0, 70.0);
}

/// @brief stat_rolling_sum: sum of the trailing window
TEST_F(WindowFunctions, RollingSumTrailingWindow) {
    expect_rolling(run_rolling(db_, "stat_rolling_sum"), 120.0, 150.0);
}

/// @brief stat_moving_avg: equals stat_rolling_mean (a NULL no longer poisons later rows)
TEST_F(WindowFunctions, MovingAvgTrailingWindow) {
    expect_rolling(run_rolling(db_, "stat_moving_avg"), 40.0, 50.0);
}

/// @brief Without NULLs only the first w-1 rows are NULL (data 1..10, window 3)
TEST_F(WindowFunctions, RollingMeanWithoutNulls) {
    std::string sql = "SELECT stat_rolling_mean(val, 3)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto r = query_doubles(db_, sql.c_str());
    ASSERT_EQ(r.size(), 10u);
    EXPECT_TRUE(std::isnan(r[0]));
    EXPECT_TRUE(std::isnan(r[1]));
    for (std::size_t i = 2; i < r.size(); ++i) {
        EXPECT_NEAR(r[i], static_cast<double>(i), 1e-9) << "row " << (i + 1);  // mean of i-1, i, i+1
    }
}

/// @brief stat_lag: row i holds the value k rows earlier, identical to SQL's lag()
///        (the SQLite version returned each row's own value and NULLed the last k rows)
TEST_F(WindowFunctions, LagMatchesBuiltinLag) {
    std::string sql = "SELECT count(*) FROM (SELECT stat_lag(val, 2)";
    sql += kOverClause;
    sql += " AS a, lag(val, 2) OVER (ORDER BY id) AS b FROM ts_data) "
           "WHERE a IS DISTINCT FROM b";
    EXPECT_EQ(query_int(db_, sql.c_str()), 0);

    std::string first = "SELECT stat_lag(val, 2)";
    first += kOverClause;
    first += " FROM ts_data ORDER BY id";
    auto r = query_doubles(db_, first.c_str());
    ASSERT_EQ(r.size(), 10u);
    EXPECT_TRUE(std::isnan(r[0]));
    EXPECT_TRUE(std::isnan(r[1]));
    EXPECT_NEAR(r[2], 10.0, 1e-9);  // row 3 <- row 1
    EXPECT_NEAR(r[3], 20.0, 1e-9);  // row 4 <- row 2
    EXPECT_TRUE(std::isnan(r[4]));  // row 5 <- row 3 (NULL)
}

// =====================================================================
// 6. stat_moving_avg
// =====================================================================

/// @brief stat_moving_avg: calling it as a plain aggregate is rejected with an error
TEST_F(WindowFunctions, MovingAvgAggregateRejected) {
    std::string err = query_error(
        db_, "SELECT stat_moving_avg(val, 3) FROM ts_data");
    EXPECT_NE(err.find("window function"), std::string::npos) << err;
}

// =====================================================================
// 7. stat_ema
// =====================================================================

/// @brief Normal case: exponentially weighted moving average (every row, via OVER)
TEST_F(WindowFunctions, EmaRowCount) {
    std::string sql = "SELECT stat_ema(val, 5)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief The first row matches the original value
TEST_F(WindowFunctions, EmaFirstRow) {
    std::string sql = "SELECT stat_ema(val, 5)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    ASSERT_GE(results.size(), 1u);
    EXPECT_NEAR(results[0], 1.0, 1e-4);
}

// =====================================================================
// 8. stat_rank
// =====================================================================

/// @brief Normal case: ranking data(1-10) (10 rows returned)
TEST_F(WindowFunctions, RankRowCount) {
    std::string sql = "SELECT stat_rank(val)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief The ranks contain every value from 1 to 10
TEST_F(WindowFunctions, RankContainsAllRanks) {
    std::string sql = "SELECT stat_rank(val)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    // Sort the ranks and confirm they are 1-10
    std::vector<double> sorted = results;
    std::sort(sorted.begin(), sorted.end());
    for (size_t i = 0; i < sorted.size(); ++i) {
        EXPECT_NEAR(sorted[i], static_cast<double>(i + 1), 1e-4)
            << "sorted rank[" << i << "]";
    }
}

// =====================================================================
// 9. stat_fillna_mean
// =====================================================================

/// @brief Normal case: NULL rows are filled with the mean (10 rows returned)
TEST_F(WindowFunctions, FillnaMeanRowCount) {
    std::string sql = "SELECT stat_fillna_mean(val)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief NULLs are filled in, leaving no NaN
TEST_F(WindowFunctions, FillnaMeanNoNaN) {
    std::string sql = "SELECT stat_fillna_mean(val)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    for (size_t i = 0; i < results.size(); ++i) {
        EXPECT_FALSE(std::isnan(results[i])) << "i=" << i << " is NaN";
    }
}

// =====================================================================
// 10. stat_fillna_median
// =====================================================================

/// @brief Normal case: 10 rows returned
TEST_F(WindowFunctions, FillnaMedianRowCount) {
    std::string sql = "SELECT stat_fillna_median(val)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief NULLs are filled in, leaving no NaN
TEST_F(WindowFunctions, FillnaMedianNoNaN) {
    std::string sql = "SELECT stat_fillna_median(val)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    for (size_t i = 0; i < results.size(); ++i) {
        EXPECT_FALSE(std::isnan(results[i])) << "i=" << i << " is NaN";
    }
}

// =====================================================================
// 11. stat_fillna_ffill
// =====================================================================

/// @brief Normal case: forward fill (10 rows returned)
TEST_F(WindowFunctions, FillnaFfillRowCount) {
    std::string sql = "SELECT stat_fillna_ffill(val)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief The first row is 10.0 (not NULL)
TEST_F(WindowFunctions, FillnaFfillFirstRow) {
    std::string sql = "SELECT stat_fillna_ffill(val)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    ASSERT_GE(results.size(), 1u);
    EXPECT_NEAR(results[0], 10.0, 1e-4);
}

// =====================================================================
// 12. stat_fillna_bfill
// =====================================================================

/// @brief Normal case: backward fill (10 rows returned)
TEST_F(WindowFunctions, FillnaBfillRowCount) {
    std::string sql = "SELECT stat_fillna_bfill(val)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

// =====================================================================
// 13. stat_fillna_interp
// =====================================================================

/// @brief Normal case: linear interpolation (10 rows returned)
TEST_F(WindowFunctions, FillnaInterpRowCount) {
    std::string sql = "SELECT stat_fillna_interp(val)";
    sql += kOverClause;
    sql += " FROM ts_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

// =====================================================================
// 14. stat_label_encode
// =====================================================================

/// @brief Normal case: categorical encoding (6 rows returned)
TEST_F(WindowFunctions, LabelEncodeRowCount) {
    std::string sql = "SELECT stat_label_encode(val)";
    sql += kOverClause;
    sql += " FROM cat_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 6u);
}

/// @brief The encoded result contains 0, 1 and 2 (three distinct values)
TEST_F(WindowFunctions, LabelEncodeRange) {
    std::string sql = "SELECT stat_label_encode(val)";
    sql += kOverClause;
    sql += " FROM cat_data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    double min_val = *std::min_element(results.begin(), results.end());
    double max_val = *std::max_element(results.begin(), results.end());
    EXPECT_NEAR(min_val, 0.0, 1e-4);
    EXPECT_NEAR(max_val, 2.0, 1e-4);
}

// =====================================================================
// 15. stat_bin_width
// =====================================================================

/// @brief Normal case: equal-width binning (10 rows returned)
TEST_F(WindowFunctions, BinWidthRowCount) {
    std::string sql = "SELECT stat_bin_width(val, 3)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

// =====================================================================
// 16. stat_bin_freq
// =====================================================================

/// @brief Normal case: equal-frequency binning (10 rows returned)
TEST_F(WindowFunctions, BinFreqRowCount) {
    std::string sql = "SELECT stat_bin_freq(val, 3)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

// =====================================================================
// 17. stat_lag
// =====================================================================

/// @brief Normal case: lag function (10 rows returned)
TEST_F(WindowFunctions, LagRowCount) {
    std::string sql = "SELECT stat_lag(val, 1)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief One row is NaN (the lagged one)
TEST_F(WindowFunctions, LagHasOneNaN) {
    std::string sql = "SELECT stat_lag(val, 1)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    int nan_count = 0;
    for (const auto& v : results) {
        if (std::isnan(v)) ++nan_count;
    }
    EXPECT_EQ(nan_count, 1);
}

// =====================================================================
// 18. stat_diff
// =====================================================================

/// @brief Normal case: first difference (10 rows returned)
TEST_F(WindowFunctions, DiffRowCount) {
    std::string sql = "SELECT stat_diff(val, 1)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief One row is NaN; the remaining 9 have a difference of 1.0
TEST_F(WindowFunctions, DiffValues) {
    std::string sql = "SELECT stat_diff(val, 1)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    int nan_count = 0;
    int one_count = 0;
    for (const auto& v : results) {
        if (std::isnan(v)) {
            ++nan_count;
        } else if (std::abs(v - 1.0) < 1e-4) {
            ++one_count;
        }
    }
    EXPECT_EQ(nan_count, 1);
    EXPECT_EQ(one_count, 9);
}

// =====================================================================
// 19. stat_seasonal_diff
// =====================================================================

/// @brief Normal case: seasonal difference (10 rows returned)
TEST_F(WindowFunctions, SeasonalDiffRowCount) {
    std::string sql = "SELECT stat_seasonal_diff(val, 3)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief Three rows are NaN; the remaining 7 have a difference of 3.0
TEST_F(WindowFunctions, SeasonalDiffValues) {
    std::string sql = "SELECT stat_seasonal_diff(val, 3)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    int nan_count = 0;
    int three_count = 0;
    for (const auto& v : results) {
        if (std::isnan(v)) {
            ++nan_count;
        } else if (std::abs(v - 3.0) < 1e-4) {
            ++three_count;
        }
    }
    EXPECT_EQ(nan_count, 3);
    EXPECT_EQ(three_count, 7);
}

// =====================================================================
// 20. stat_outliers_iqr
// =====================================================================

/// @brief Normal case: IQR outlier detection (10 rows returned)
TEST_F(WindowFunctions, OutliersIqrRowCount) {
    std::string sql = "SELECT stat_outliers_iqr(val)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief data(1-10): no outliers -> all 0.0
TEST_F(WindowFunctions, OutliersIqrNoOutliers) {
    std::string sql = "SELECT stat_outliers_iqr(val)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    for (size_t i = 0; i < results.size(); ++i) {
        if (!std::isnan(results[i])) {
            EXPECT_NEAR(results[i], 0.0, 1e-4) << "i=" << i;
        }
    }
}

// =====================================================================
// 21. stat_outliers_zscore
// =====================================================================

/// @brief Normal case: z-score outlier detection (10 rows returned)
TEST_F(WindowFunctions, OutliersZscoreRowCount) {
    std::string sql = "SELECT stat_outliers_zscore(val)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief data(1-10): no outliers -> all 0.0
TEST_F(WindowFunctions, OutliersZscoreNoOutliers) {
    std::string sql = "SELECT stat_outliers_zscore(val)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    for (size_t i = 0; i < results.size(); ++i) {
        if (!std::isnan(results[i])) {
            EXPECT_NEAR(results[i], 0.0, 1e-4) << "i=" << i;
        }
    }
}

// =====================================================================
// 22. stat_outliers_mzscore
// =====================================================================

/// @brief Normal case: modified z-score outlier detection (10 rows returned)
TEST_F(WindowFunctions, OutliersMzscoreRowCount) {
    std::string sql = "SELECT stat_outliers_mzscore(val)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief data(1-10): no outliers -> all 0.0
TEST_F(WindowFunctions, OutliersMzscoreNoOutliers) {
    std::string sql = "SELECT stat_outliers_mzscore(val)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    for (size_t i = 0; i < results.size(); ++i) {
        if (!std::isnan(results[i])) {
            EXPECT_NEAR(results[i], 0.0, 1e-4) << "i=" << i;
        }
    }
}

// =====================================================================
// 23. stat_winsorize
// =====================================================================

/// @brief Normal case: winsorization (10 rows returned)
TEST_F(WindowFunctions, WinsorizeRowCount) {
    std::string sql = "SELECT stat_winsorize(val, 10)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    EXPECT_EQ(results.size(), 10u);
}

/// @brief The result contains finite values
TEST_F(WindowFunctions, WinsorizeHasFiniteValues) {
    std::string sql = "SELECT stat_winsorize(val, 10)";
    sql += kOverClause;
    sql += " FROM data ORDER BY id";
    auto results = query_doubles(db_, sql.c_str());
    int finite_count = 0;
    for (const auto& v : results) {
        if (std::isfinite(v)) ++finite_count;
    }
    EXPECT_EQ(finite_count, 10);
}

// =====================================================================
// 24-26. stat_bonferroni / stat_bh_correction / stat_holm_correction
//
// Multiple testing corrections. Expected values are measured from R 4.4.2 p.adjust().
// Enforcing monotonicity means a scalar form evaluating one row at a time cannot
// express these, so they are implemented as window functions collecting every row.
// =====================================================================

/// @brief Create a p-value table for the correction tests
static void create_pvalue_table(duckdb::Connection* db, const char* name,
                                 const char* values) {
    // SQLite numbered INTEGER PRIMARY KEY rows automatically; DuckDB needs a sequence
    std::string sql = "CREATE SEQUENCE ";
    sql += name;
    sql += "_seq";
    exec_sql(db, sql.c_str());
    sql = "CREATE TABLE ";
    sql += name;
    sql += "(id INTEGER PRIMARY KEY DEFAULT nextval('";
    sql += name;
    sql += "_seq'), p DOUBLE)";
    exec_sql(db, sql.c_str());
    sql = "INSERT INTO ";
    sql += name;
    sql += "(p) VALUES ";
    sql += values;
    exec_sql(db, sql.c_str());
}

/// @brief Run a correction as a window function over the full frame
static std::vector<double> run_correction(duckdb::Connection* db, const char* func,
                                           const char* table) {
    std::string sql = "SELECT ";
    sql += func;
    sql += "(p)";
    sql += kOverClause;
    sql += " FROM ";
    sql += table;
    sql += " ORDER BY id";
    return query_doubles(db, sql.c_str());
}

/// @brief Regression: a case needing the monotonicity step. The old scalar form
///        returned 0.12/0.0615/0.042, whereas R p.adjust(method="BH") gives 0.042 throughout.
TEST_F(WindowFunctions, BhCorrectionEnforcesMonotonicity) {
    create_pvalue_table(db_, "pv", "(0.040),(0.041),(0.042)");
    auto r = run_correction(db_, "stat_bh_correction", "pv");
    ASSERT_EQ(r.size(), 3u);
    EXPECT_NEAR(r[0], 0.042, 1e-9);
    EXPECT_NEAR(r[1], 0.042, 1e-9);
    EXPECT_NEAR(r[2], 0.042, 1e-9);
}

/// @brief Regression: the old scalar form returned 0.042 for the largest p-value,
///        producing a false positive; R p.adjust(method="holm") gives 0.12 throughout.
TEST_F(WindowFunctions, HolmCorrectionEnforcesMonotonicity) {
    create_pvalue_table(db_, "pv", "(0.040),(0.041),(0.042)");
    auto r = run_correction(db_, "stat_holm_correction", "pv");
    ASSERT_EQ(r.size(), 3u);
    EXPECT_NEAR(r[0], 0.12, 1e-9);
    EXPECT_NEAR(r[1], 0.12, 1e-9);
    EXPECT_NEAR(r[2], 0.12, 1e-9);
}

/// @brief Normal case: BH correction matches R p.adjust(c(0.001,0.5,0.9),"BH")
TEST_F(WindowFunctions, BhCorrectionMatchesR) {
    create_pvalue_table(db_, "pv", "(0.001),(0.5),(0.9)");
    auto r = run_correction(db_, "stat_bh_correction", "pv");
    ASSERT_EQ(r.size(), 3u);
    EXPECT_NEAR(r[0], 0.003, 1e-9);
    EXPECT_NEAR(r[1], 0.75, 1e-9);
    EXPECT_NEAR(r[2], 0.90, 1e-9);
}

/// @brief Normal case: Holm correction matches R p.adjust(c(0.001,0.5,0.9),"holm")
TEST_F(WindowFunctions, HolmCorrectionMatchesR) {
    create_pvalue_table(db_, "pv", "(0.001),(0.5),(0.9)");
    auto r = run_correction(db_, "stat_holm_correction", "pv");
    ASSERT_EQ(r.size(), 3u);
    EXPECT_NEAR(r[0], 0.003, 1e-9);
    EXPECT_NEAR(r[1], 1.0, 1e-9);
    EXPECT_NEAR(r[2], 1.0, 1e-9);
}

/// @brief Normal case: Bonferroni correction (window form) matches R
TEST_F(WindowFunctions, BonferroniWindowMatchesR) {
    create_pvalue_table(db_, "pv", "(0.040),(0.041),(0.042)");
    auto r = run_correction(db_, "stat_bonferroni", "pv");
    ASSERT_EQ(r.size(), 3u);
    EXPECT_NEAR(r[0], 0.120, 1e-9);
    EXPECT_NEAR(r[1], 0.123, 1e-9);
    EXPECT_NEAR(r[2], 0.126, 1e-9);
}

/// @brief Normal case: clamped at 1.0 (Bonferroni, matching R)
TEST_F(WindowFunctions, BonferroniWindowClampsAtOne) {
    create_pvalue_table(db_, "pv", "(0.5),(0.6),(0.7)");
    auto r = run_correction(db_, "stat_bonferroni", "pv");
    ASSERT_EQ(r.size(), 3u);
    for (const auto& v : r) EXPECT_NEAR(v, 1.0, 1e-9);
}

/// @brief Monotonicity: for both BH and Holm the corrected values follow the p-value order
TEST_F(WindowFunctions, CorrectionsAreMonotone) {
    create_pvalue_table(db_, "pv",
                        "(0.001),(0.008),(0.039),(0.041),(0.042),(0.6),(0.99)");
    for (const char* func : {"stat_bh_correction", "stat_holm_correction"}) {
        auto r = run_correction(db_, func, "pv");
        ASSERT_EQ(r.size(), 7u) << func;
        // The input is inserted in ascending order, so the corrections must be non-decreasing
        for (std::size_t i = 1; i < r.size(); ++i) {
            EXPECT_LE(r[i - 1], r[i] + 1e-12)
                << func << ": monotonicity broken at index " << i;
        }
    }
}

/// @brief Boundary: with a single row nothing is corrected and the p-value is returned as is
TEST_F(WindowFunctions, CorrectionSingleRowIsUnchanged) {
    create_pvalue_table(db_, "pv", "(0.03)");
    for (const char* func : {"stat_bonferroni", "stat_bh_correction",
                             "stat_holm_correction"}) {
        auto r = run_correction(db_, func, "pv");
        ASSERT_EQ(r.size(), 1u) << func;
        EXPECT_NEAR(r[0], 0.03, 1e-9) << func;
    }
}

/// @brief Error case: NULL rows stay NULL and are excluded from the correction
TEST_F(WindowFunctions, CorrectionPreservesNulls) {
    create_pvalue_table(db_, "pv", "(0.001),(NULL),(0.5),(0.9)");
    auto r = run_correction(db_, "stat_bh_correction", "pv");
    ASSERT_EQ(r.size(), 4u);
    EXPECT_TRUE(std::isnan(r[1])) << "a NULL row should return NULL";
    // Only the 3 non-NULL values are corrected, giving the same result as without the NULL
    EXPECT_NEAR(r[0], 0.003, 1e-9);
    EXPECT_NEAR(r[2], 0.75, 1e-9);
    EXPECT_NEAR(r[3], 0.90, 1e-9);
}

/// @brief Error case: all rows NULL returns NULL for every row
TEST_F(WindowFunctions, CorrectionAllNullsReturnsNull) {
    create_pvalue_table(db_, "pv", "(NULL),(NULL)");
    auto r = run_correction(db_, "stat_bh_correction", "pv");
    ASSERT_EQ(r.size(), 2u);
    for (const auto& v : r) EXPECT_TRUE(std::isnan(v));
}

// =====================================================================
// NULL parameters and NULL / Inf by kind of window function
// (doc/nan_notes.md sections 3 and 5)
// =====================================================================

/// @brief Run a window function over a table with columns id and val, in id order
static std::vector<double> window_rows(duckdb::Connection* db, const std::string& call,
                                       const std::string& table = "ts_data") {
    std::string sql = "SELECT " + call + kOverClause + " FROM " + table + " ORDER BY id";
    return query_doubles(db, sql.c_str());
}

/// @brief Compare rows with the expected values; a NaN expectation means NULL
static void expect_rows(const std::vector<double>& actual, const std::vector<double>& expected) {
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i) {
        if (std::isnan(expected[i])) {
            EXPECT_TRUE(std::isnan(actual[i])) << "row " << i + 1 << " should be NULL";
        } else {
            EXPECT_NEAR(actual[i], expected[i], 1e-9) << "row " << i + 1;
        }
    }
}

/// @brief NULL marker for expect_rows
static const double kNull = std::numeric_limits<double>::quiet_NaN();

/// @brief stat_fillna_median fills with the median of the observed values
///        (observed: 10 20 40 50 30 70 90 100, median 45; v0.4.0 of statcpp filled 40)
TEST_F(WindowFunctions, FillnaMedianTrueMedian) {
    expect_rows(window_rows(db_, "stat_fillna_median(val)"),
                {10.0, 20.0, 45.0, 40.0, 50.0, 30.0, 70.0, 45.0, 90.0, 100.0});
}

/// @brief A NULL parameter makes every row NULL, as SQL's lag(v, NULL) does
///        (it used to be read as 0 and replaced by a window or lag of 1)
TEST_F(WindowFunctions, NullParameterReturnsNullRows) {
    for (const char* call : {"stat_rolling_mean(val, NULL)", "stat_lag(val, NULL)",
                             "stat_bin_width(val, NULL)"}) {
        auto rows = window_rows(db_, call);
        ASSERT_EQ(rows.size(), 10u) << call;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            EXPECT_TRUE(std::isnan(rows[i])) << call << " row " << i + 1;
        }
    }
}

/// @brief Cumulative: stat_ema carries its state, so every row after the first NULL is NULL
TEST_F(WindowFunctions, EmaNullPropagatesToLaterRows) {
    // span 3 -> alpha 0.5: 10, 0.5 * 20 + 0.5 * 10 = 15, then NULL from row 3 on
    expect_rows(window_rows(db_, "stat_ema(val, 3)"),
                {10.0, 15.0, kNull, kNull, kNull, kNull, kNull, kNull, kNull, kNull});
}

/// @brief Per row: the statistic comes from the non-NULL rows and the NULL rows stay NULL
TEST_F(WindowFunctions, PerRowFunctionsKeepNullRows) {
    // ranks of 10 20 40 50 30 70 90 100 among the eight observed values
    expect_rows(window_rows(db_, "stat_rank(val)"), {1.0, 2.0, kNull, 4.0, 5.0, 3.0, 6.0, kNull, 7.0, 8.0});
    for (const char* call : {"stat_label_encode(val)", "stat_bin_width(val, 3)", "stat_bin_freq(val, 3)",
                             "stat_outliers_iqr(val)", "stat_outliers_zscore(val)", "stat_outliers_mzscore(val)",
                             "stat_winsorize(val, 0.1)"}) {
        auto rows = window_rows(db_, call);
        ASSERT_EQ(rows.size(), 10u) << call;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const bool null_row = (i == 2 || i == 7);  // ids 3 and 8
            EXPECT_EQ(std::isnan(rows[i]), null_row) << call << " row " << i + 1;
        }
    }
}

/// @brief Imputation: a NULL at the start (ffill, interp) or the end (bfill, interp) stays NULL
TEST_F(WindowFunctions, FillnaEdgesStayNull) {
    exec_sql(db_, "CREATE TABLE edges (id INTEGER PRIMARY KEY, val DOUBLE)");
    exec_sql(db_, "INSERT INTO edges VALUES (1,NULL),(2,20),(3,NULL),(4,40),(5,NULL)");
    expect_rows(window_rows(db_, "stat_fillna_ffill(val)", "edges"), {kNull, 20.0, 20.0, 40.0, 40.0});
    expect_rows(window_rows(db_, "stat_fillna_bfill(val)", "edges"), {20.0, 20.0, 40.0, 40.0, kNull});
    expect_rows(window_rows(db_, "stat_fillna_interp(val)", "edges"), {kNull, 20.0, 30.0, 40.0, kNull});
    expect_rows(window_rows(db_, "stat_fillna_mean(val)", "edges"), {30.0, 20.0, 30.0, 40.0, 30.0});
}

/// @brief Inf in a rolling window: a window whose value is Inf (or NaN) is returned as NULL,
///        as with the aggregates. Since statcpp 0.8.0 the rolling sum counts infinite values
///        instead of summing them, so only the windows that contain the Inf are NULL and the
///        window after it is finite again (as R's zoo::rollapply with sum);
///        stat_moving_avg sums each window (as R's stats::filter) and gives the same rows
TEST_F(WindowFunctions, InfInRollingWindows) {
    exec_sql(db_, "CREATE TABLE infs (id INTEGER PRIMARY KEY, val DOUBLE)");
    exec_sql(db_, "INSERT INTO infs VALUES (1,1),(2,'inf'::DOUBLE),(3,2),(4,3)");
    expect_rows(window_rows(db_, "stat_rolling_mean(val, 2)", "infs"), {kNull, kNull, kNull, 2.5});
    expect_rows(window_rows(db_, "stat_moving_avg(val, 2)", "infs"), {kNull, kNull, kNull, 2.5});
}

/// @brief Boundary: equal-frequency bins differ in size by at most one. Since statcpp 0.8.0 the
///        value of rank i (from 0) goes to bin floor(i * n_bins / n): 9 values in 4 bins give sizes
///        3 2 2 2 (before: 3 3 3 0) and 10 values in 3 bins give 4 3 3 (before: 4 4 2). The larger
///        bins are spread out, so 10 values in 4 bins give 3 2 3 2, unlike DuckDB's ntile (3 3 2 2)
TEST_F(WindowFunctions, BinFreqBalancedSizes) {
    exec_sql(db_, "CREATE TABLE b9 (id INTEGER PRIMARY KEY, val DOUBLE)");
    exec_sql(db_, "INSERT INTO b9 SELECT i, i FROM range(1, 10) t(i)");
    expect_rows(window_rows(db_, "stat_bin_freq(val, 4)", "b9"), {0, 0, 0, 1, 1, 2, 2, 3, 3});
    expect_rows(window_rows(db_, "stat_bin_freq(val, 3)", "data"), {0, 0, 0, 0, 1, 1, 1, 2, 2, 2});
    expect_rows(window_rows(db_, "stat_bin_freq(val, 4)", "data"), {0, 0, 0, 1, 1, 2, 2, 2, 3, 3});
}

/// @brief A NaN value in the data reaches statcpp; a per-row statistic that needs
///        ordering, such as stat_outliers_iqr, then fails as R's quantile() does
TEST_F(WindowFunctions, NanValueIsError) {
    exec_sql(db_, "CREATE TABLE nans (id INTEGER PRIMARY KEY, val DOUBLE)");
    exec_sql(db_, "INSERT INTO nans VALUES (1,1),(2,'nan'::DOUBLE),(3,2),(4,3)");
    std::string sql = std::string("SELECT stat_outliers_iqr(val)") + kOverClause + " FROM nans";
    EXPECT_NE(query_error(db_, sql.c_str()), "");
}
