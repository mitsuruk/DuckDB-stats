# 変更履歴

DuckDB-stats の変更履歴を記録する。

本プロジェクトは [セマンティック バージョニング](https://semver.org/lang/ja/) に従う。

## [Unreleased]

### 追加

- **sqlite3-stats の DuckDB への初回移植。** DuckDB の C++ 拡張 API で作るロード可能拡張
  (`ext_funcs.duckdb_extension`、DuckDB v1.5.6)として提供する。
  sqlite3-stats の全 258 関数を備える。統計処理のコードはそのまま引き継ぎ、
  R の既定の欠損値処理に従う statcpp v0.8.0 に処理を委ねる。
- ウィンドウ関数は DuckDB のカスタムウィンドウコールバックで実装した。結果はパーティションごとに 1 度計算し、
  行ごとに返す。`OVER (ORDER BY ...)` で呼び出し、`PARTITION BY` にも対応する。
- **`NULL` の SQL の慣例**(sqlite3-stats と同じ):
  - 集約関数は `NULL` の行を無視する(2 カラム関数とグループ列付き関数は、いずれかの列が `NULL` の行を無視する)。
    行がない場合や結果が NaN / Inf の場合は `NULL` を返す。
  - スカラー関数は、いずれかの引数が `NULL` なら `NULL` を返す。省略可能な引数を省略した場合は既定値を使う。
  - パラメータが `NULL` なら、集約関数は `NULL` を返し、
    ウィンドウ関数は SQL の `lag(v, NULL)` と同じく全行 `NULL` を返す。
- **データ中の NaN** は、DuckDB では `NULL` と区別される値である。NaN は statcpp に渡され、R の `NA` と同じく扱われる。
  記述統計と相関は `NULL` を返し、検定とモデルは NaN の行を除いて計算し、分位点や順序に基づく関数は
  "data contains NaN" のエラーになる。
- `doc/nan_notes.md` / `doc/nan_notes-ja.md`: `NULL`、NaN、Inf の扱いを関数の種類ごとにまとめた。
- Google Test スイート(486 件)と結合テストランナー `a.out`(デモ 266 件)。スイートには sqlite3-stats のテスト、
  ローリング統計量・`stat_moving_avg`・`stat_lag` の値のテスト、上記の `NULL`・NaN・Inf の規則のテストを含む。
- Linux では、DuckDB 自身の Linux 用拡張と同じく、DuckDB を拡張に静的リンクする。
  Linux の公式 duckdb CLI はシンボルを公開しないため。Ubuntu 24.04 の公式 CLI v1.5.6 にロードできる。
- `tests/sample/`: そのまま実行できる 100 件のサンプルデータベースと 7 つのクエリ。
- **ドキュメントサイト**: `Deploy Docs` ワークフローが `main` への push のたびに `doc/` を MkDocs
  (`mkdocs build --strict`)でビルドし、<https://mitsuruk.github.io/DuckDB-stats/> に公開する。手動でも起動できる。

### 変更(sqlite3-stats との違い)

- **`stat_bonferroni(p, m)` を `stat_bonferroni_scalar(p, m)` に改名した。** DuckDB ではスカラー関数に
  ウィンドウ関数 `stat_bonferroni(p)` と同じ名前を付けられないため。関数数は 259 になる。
- ウィンドウ関数は全行フレームではなく `OVER (ORDER BY id)` で呼び出す。`OVER ()`、全行フレーム、
  `OVER` なしの呼び出しは、誤った値を返すのではなくエラーになる。
- ウィンドウ関数の結果が Inf の場合は、集約関数と同じく `NULL` を返す(sqlite3-stats は Inf を返す)。
- 可変個の引数を受けるスカラー関数は、受け付ける引数の数ごとのオーバーロードとして登録した。
  引数の数が誤っていればバインドエラーになる。
- 戻り値の型は `DOUBLE`、`BIGINT`、`VARCHAR`(JSON の結果は `VARCHAR`)。
- `_rand` 系のスカラー関数は `VOLATILE` とし、DuckDB が定数畳み込みしないようにした。
- Windows (MSVC) には対応しない。

### 修正(以前の sqlite3-stats と statcpp の不具合)

- **ローリング統計量**(`stat_rolling_mean` / `std` / `min` / `max` / `sum`):
  行 *i* に行 *i* から*始まる*窓の値が入り、
  末尾の行が `NULL` になっていた(ドキュメントと矛盾)。行 *i* には行 *i* で終わる窓の値が入るようにし、
  `NULL` を含む窓は `NULL` にした。
- **`stat_rolling_min` / `stat_rolling_max`** は、`NULL` が窓の先頭にない限り無視していた。
  他のローリング統計量と同じく、そのような窓は `NULL` を返すようにした。
- **`stat_moving_avg`**: `NULL` が 1 つあると、それ以降の全行が `NULL` になっていた。同じ末尾揃えの窓を使い、
  `stat_rolling_mean` と同じ値を返すようにした。Inf を含む窓でも同じ値になる(statcpp 0.8.0 から。下記)。
- **`stat_fillna_median`** は、データ数が偶数のとき中央の 2 値の小さい方で埋めていた(45 ではなく 40)。
  中央値で埋めるようにした。
- **`stat_lag`** は各行自身の値を返し、末尾の *k* 行を `NULL` にしていた。SQL の `lag()` と同じく
  *k* 行前の値を返すようにした。
- `NULL` のパラメータやスカラー関数の引数を 0 として読むか、既定値に置き換えていた。`NULL` を返すようにした。
- ドキュメント: SQL 例 2 件で `FROM` が抜けていた。いくつかの例でウィンドウ関数を `OVER` なしで呼んでいた。
  関数一覧の戻り値型 9 件が誤っていた
  (`stat_odds_ratio`、`stat_relative_risk`、`stat_risk_difference` は JSON テキスト、
  `stat_binomial_coef` は実数、`stat_n_*` のサンプルサイズ関数は整数を返す)。
- 結合テストランナー: デモ [123] と [125] は存在しない列を参照していて、常に失敗していた。
  小さなカテゴリデータのテーブルを使うようにした。
- **statcpp v0.5.1** で、範囲外読み出し、未定義動作、無限ループを修正した。
  正しい引数に対する結果は変わらない。結果が未定義だった次の引数は、SQL のエラーになる。
  - `stat_bin_width()` のデータに Inf がある場合。
    double の範囲を超える有限の幅は正しく分割するようにした。
  - `stat_n_t1()`、`stat_n_t2()`、`stat_n_prop()`、`stat_n_moe_prop()`、
    `stat_n_moe_mean()` で、標本数を表現できない場合(効果量や許容誤差が 0 に近い場合など)。
  - `stat_poisson_quantile()` と `stat_nbinom_quantile()` のパラメータが無限大の場合。

  `stat_duniform_pmf()`、`stat_duniform_cdf()`、`stat_duniform_quantile()` は、
  `b - a` が 64 ビット整数をあふれる場合も正しい結果を返す。
  `stat_beta_rand()` は、形状パラメータが極めて小さい場合もハングしない。
- **INT64_MAX を超える整数の結果が負になっていた**: `stat_n_t1()`、`stat_n_t2()`、
  `stat_n_prop()`、`stat_n_moe_prop()`、`stat_n_moe_mean()`、`stat_poisson_quantile()`、
  `stat_geometric_quantile()`、`stat_nbinom_quantile()` は、statcpp の符号なしの結果を
  そのまま符号付き 64 ビット整数に変換していたため、9223372036854775807 を超える結果が
  負の値になっていた(`stat_n_moe_mean(1.0, 1.767e9, 0.95)` など)。SQL のエラーにした。
  `stat_poisson_rand()`、`stat_geometric_rand()`、`stat_nbinom_rand()` の乱数も同じである。
  statcpp は平均を 2^63 未満に制限するが、1 回の乱数が INT64_MAX を超えることがある
  (`stat_poisson_rand(9.2233720368e18)` の約半数が負の値になっていた)。
- **statcpp v0.8.0** で、statcpp 0.6.0、0.7.0、0.8.0 の統計的な修正を取り込んだ。
  本拡張のソースの変更は不要だった。ほとんどの結果は末尾の桁が変わるだけである。
  次の引数では結果が変わる(R が値を定義するものは R と照合した)。
  - **新たな SQL エラー。** `Inf` や `-Inf` を含むデータに対する `stat_shapiro_wilk()` と `stat_ks_test()`。
    以前はこのようなデータを正規分布と判定していた(W = 1, p = 1 と D = 0, p = 1)。
    平均や形状が 2^53 程度以上のときの平均付近での `stat_poisson_cdf()`、`stat_poisson_quantile()`、
    ガンマ分布・カイ二乗分布の CDF と分位点。以前は `NULL` や検査されていない値を返していた
    (`stat_poisson_quantile(0.5, 1e17)`)。
    R の `t.test()` と同じ基準で、丸め誤差の範囲で分散が 0 のデータ:
    `stat_t_test()` と `stat_t_test_paired()`
    (`{0.1, 0.1, 0.1}` で t = 1.0e16, p = 0 を返していた)、
    `stat_population_skewness()`(-1 を返していた)、定数列に対する `stat_pearson_r()` と
    `stat_permutation_corr()`(0 と p = 0.000999 を返していた)。
    列の値がすべて同順位のときの `stat_kendall_tau()`(0 を返していた)。
    平均が 2^63 以上のときの `stat_poisson_rand()`、`stat_geometric_rand()`、`stat_nbinom_rand()`
    (-1 を返していた)。`r = Inf` の `stat_nbinom_rand()` と n が 2^53 を超える `stat_binomial_rand()`
    (終了しなかった)。
  - **NaN のパラメータ(DuckDB のみ)。** NaN は `NULL` と違い、値として statcpp に渡る。
    分布のパラメータが NaN なら `NULL` を返す(`stat_uniform_cdf(5, 'nan'::DOUBLE, 1)`、以前は 1)。
    `stat_ci_prop_diff()`、`stat_moe_prop()`、`stat_moe_prop_worst()` の信頼水準が NaN なら
    SQL のエラーになる(以前は `NULL`)。
  - **`stat_tukey_hsd()`**: 群が多くてもスチューデント化範囲の分位点が正確になり、区間と判定が
    R の `TukeyHSD()` と一致する(51 個 × 20 群の例で有意なペアは 49 組、以前は 0 組)。
  - **`stat_rolling_mean()` / `stat_rolling_sum()`**: `stat_moving_avg()` と同じく、
    `NULL` になるのは `Inf` を含む窓だけになった。以前はそれより後の窓がすべて `NULL` だった。
  - **`stat_bin_freq()`**: ビンの件数の差が高々 1 になった
    (10 個を 3 ビン: 4 3 3、以前は 4 4 2。9 個を 4 ビン: 3 2 2 2、以前は 3 3 3 0)。
    件数の多いビンは分散して置かれるため、DuckDB の `ntile()` とは必ずしも一致しない
    (10 個を 4 ビン: 3 2 3 2、`ntile(4)` は 3 3 2 2)。
  - **`stat_percentile()` / `stat_quartile()`**: `Inf` の隣の順序統計量ちょうどの位置では、その値を返す
    (`{1, 2, Inf}` の中央値は 2、以前は `NULL`)。
  - **`stat_kendall_tau()`**: 等しい無限大の 2 値を同順位として数える
    (`x = {1, 2, 3, Inf, Inf}`、`y = 1..5` で 0.8 ではなく 0.9487)。
  - **`stat_weighted_mean()`**: 重みが 0 の項は、値が無限大でも除く
    (`{Inf, 1, 2}`、重み `{0, 1, 1}` で 1.5、以前は `NULL`)。
  - **`stat_weighted_median()` / `stat_weighted_percentile()`**: 累積重みがちょうど半分になるときは
    中央の 2 値の平均を返す(`{1, 2, 3, 4}`、重み `{0.3, 0.4, 0.4, 0.3}` で 2.5、以前は 3)。
    重みが 0 の値は計算に加わらない(`{1, 2, 3}`、重み `{1, 0, 1}`、p = 0.5 で 2、以前は 1.5)。
  - **`stat_shapiro_wilk()`**: n <= 5 でも R の `shapiro.test()` と一致する
    (`{1, 2, 3, 4, 12}` で W = 0.7868, p = 0.0630、以前は W = 0.7714, p = 0.0464)。
  - **`stat_pearson_r()`**: 1e100 程度の値でも 0 にアンダーフローしない。
  - **`stat_levene()`**: どの群にも群内のばらつきがないとき F は無限大になり、
    `"statistic": null`、`"p_value": 0` を返す(以前は F = 0, p = 1)。
  - **`stat_minkowski_dist()`**: `p = 'inf'::DOUBLE` でチェビシェフ距離を返す。以前はどの入力でも 1 を返していた。
  - **`stat_wilcoxon()`**: 統計量が帰無仮説の平均ちょうどのとき p = 1
    (`val` 1-10 と 5.5 の比較で、以前は 0.959)。
  - **`stat_ks_test()`**: n > 100 では Dallal and Wilkinson の指定どおり
    D を (n / 100)^0.49 倍して p 値を求める。
    以前は大標本の p 値が小さすぎた。
  - **分位点**: `stat_t_quantile()` は裾でも相対精度を保つ
    (`stat_t_quantile(1e-12, 10)` は -40.532、以前は -26.33)。
    `stat_nbinom_quantile(0.001, 10, 10 / (10 + 1e7))` は 2960517(以前は 1227822)。
    `stat_geometric_quantile(0.5, 5e-20)` は 0 を返さず INT64_MAX のエラーになる。
    確率が離散分布の CDF の段差ちょうどのときは、R と同じく CDF(k) >= p となる最小の k を返す
    (`stat_binomial_quantile(0.5, 7, 0.5)` は 3、以前は 4。`stat_poisson_quantile()` と
    `stat_geometric_quantile()` も同様)。
    `stat_beta_quantile()` と `stat_f_quantile()` は裾でも正確になった
    (`stat_f_quantile(0.99, 1, 0.1)` は 2.699e38、以前は 9.56e14)。
  - **CDF と正確検定**: `stat_poisson_cdf(0, 50)` は 1.93e-22(以前は 0)。
    形状が 1e4 程度以上の二項分布・ガンマ分布の CDF が正確になった
    (`stat_binomial_cdf(5000000, 10000000, 0.5)` は 0.50012614、以前は 0.4726。
    R は 0.50012616 で、相対差は 3e-8)。
    `stat_fisher_exact(100, 0, 0, 100)` は p = 2.2e-59(以前は 9.3e-11)。

  結合テストのデモ 266 件は、乱数を使う関数、上記の `stat_wilcoxon()` と `stat_bin_freq()`、
  相対差 3e-9 以下の差(23 行)を除いて同じ出力になる。Google Test は 486 件。
  既存のテスト 2 件を更新し(`Inf` の後のローリング窓、`stat_geometric_quantile()` で確かめる INT64_MAX のエラー)、
  上記の変更を確かめる 30 件と、INT64_MAX を超える乱数を確かめる 2 件を追加した。
- **statcpp v0.8.1** で、Linux での `stat_geometric_rand()` を修正した。statcpp 0.8.0 は
  `std::geometric_distribution` で乱数を作っており、GCC の標準ライブラリ(libstdc++)はこれを
  `log(1.0 - p)` から計算する。p が約 1.1e-16 未満だとこれが 0 になり、すべての乱数が未定義動作だった。
  x86-64 の CI では `stat_geometric_rand(2.2e-18)` が
  「result is too large for a 64-bit signed integer」のエラーになり、
  p = 1e-16 付近では平均が 10% 小さかった。macOS (libc++) は影響を受けていなかった。
  statcpp 0.8.1 は `log1p(-p)` を使う逆関数法で乱数を作るため、`stat_geometric_rand()` の乱数は
  どのプラットフォームでも以前と変わる。この拡張のソースの変更は不要で、既存のテスト
  `RandDrawBelowInt64MaxIsReturned` が不具合を検出した。
  statcpp 0.8.1 では、libstdc++ で `stat_nbinom_rand()` が戻らない不具合も直した。
  上限付近(`stat_nbinom_rand(1, 1.087e-19)`)では、ポアソン分布の平均になるガンマ乱数が
  確率 13% で 2^64 を超え、`std::poisson_distribution` が無限ループしていた。
  このような乱数は「result is too large to represent」のエラーになる。通常の引数の乱数は変わらない。
  テスト `RandDrawAboveInt64MaxRaisesSqlError` が CI で通ったのは、先に INT64_MAX 超過のエラーが
  出たためで、sqlite3-stats を g++-16 でビルドすると止まった。

### ドキュメント

- **動作確認環境**(`README.md` / `README-ja.md`): macOS と Ubuntu の項目に、コンパイラのバージョンを
  完全な形で記載した。Apple clang 21.0.0 (clang-2100.4.1.1) と Ubuntu 24.04 の g++-13 13.3.0
  (以前は GCC 13.2 / 13.3)。
- **謝辞**(`README.md` / `README-ja.md`): AI 利用の記述を書き直した。
  Claude Code for VS Code Opus 5.5 Medium と OpenAI ChatGPT 6.2 Sol を挙げ、その用途を列挙する。
  以前の Claude Code for VS Code の項目を置き換え、statcpp の項目は残した。
