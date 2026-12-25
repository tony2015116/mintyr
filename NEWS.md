# mintyr 0.2.4

## Breaking changes

* `desc_stats()` now returns a **wide** table by default and has five main
  arguments: `data`, `cols`, `by`, `stats` and `names_from`. The order of the
  first three is unchanged. Calls without `shape` used to give the long shape;
  add `names_from = NULL` to get it back. Calls without any statistic used to
  give the numbers of `"common"`; they now give a report table of
  `"mean ± sd"` with a total row, add `stats = "common"` for the numbers.
  All other arguments are options in `...` and must be named. The older
  `type`, `fmt`, `probs` and `shape` still work, and calls that state both the
  statistics and `shape` return the same tables as before.

## New features

* `stats` of `desc_stats()` takes text templates (`"{mean:1} ({n})"`),
  statistic names including percentiles (`c("n", "mean", "q2.5")`) or one
  preset (`"mean_sd"`).
* `names_from` chooses what becomes the columns: the variables (default), one
  or more grouping columns, or nothing (`NULL`, long shape). With two grouping
  columns the subtotals of rows and columns are computed from the records.
* `desc_stats()` counts records and their proportions: `count`, `prop_row`,
  `prop_col` and `prop_all`, e.g. `stats = "{count} ({prop_row:1%})"`. No
  numeric column is needed for this.

## Performance

* `desc_stats()` computes the statistics in a small C++ routine (also used by
  `top_perc()`, whose time is mostly spent on selecting the records). Rows are
  grouped once and columns are read in place, so tables with many variables or
  many groups are much faster and need less memory. The package now contains
  compiled code: installing from source needs a compiler (Rtools on Windows);
  CRAN binaries do not.
* Group means are now identical to `mean()` in base R down to the last bit.
  Rounded values that lie exactly halfway (a mean of 28.075 shown with two
  decimals) can therefore differ from 0.2.3 by one in the last digit.

## Bug fixes

* `skew` and `kurt` are `NA` for groups whose values are all equal; rounding
  errors could give arbitrary numbers. They are also more accurate for values
  far from zero.
* `integer64` columns gave wrong statistics; they are now treated as numbers.
* Quantiles of data with infinite values follow `stats::quantile()` instead of
  being `NaN`.
* `desc_stats(shape = "wide")` stops when a label equals a `by` column, which
  used to overwrite the groups, and no longer drops empty columns of variables
  whose name starts with the total label (e.g. `Total_weight`).
* `desc_stats()` stops when a summarised or grouping column name occurs more
  than once in `data`; the second column used to be ignored silently.
* Duplicated `probs` are used once, percentiles that are very close get
  distinct names, and asking for `q1` / `q3` together with the 1% / 3%
  percentile gives a clear error.
* No more `min()` / `max()` warnings for empty input or all-`NA` columns, and a
  clear error for matrix columns.

# mintyr 0.2.3

## New features

* New article "用 HIBLUP 运行五个场景" (Chinese) with HIBLUP shell scripts that
  run the files written by `export_scenarios()` end to end: relationship
  matrix, full-data variance components, and cross-validation with fixed
  variance components (`--mme`) or per-fold REML. The scripts live in the
  `hiblup/` folder of the GitHub repository and are not part of the installed
  package, so they can be updated between releases. Tested with HIBLUP 1.7.0.
* `cv_folds()` assigns every **individual** (not every row) to a fold, within
  each group and independently in each repeat, so that one fold table can be
  shared by every trait, trait pair and model. All records of an individual
  stay in the same fold; `strata` and `seed` work as in `split_cv()`. Repeats
  are generated one after another, so with the same `seed` increasing
  `repeats` later leaves the existing repeats unchanged.
* `apply_folds()` cuts any nested table (`w2l_nest()`, `c2p_nest()`,
  `r2p_nest()`, ...) into training / validation sets with such a fold table,
  matching rows by ID instead of by position. `ref = "others"` adds all
  records of the other groups to every training set (reference population
  enlarged by another herd / line). Nested rows that differ only in the group
  are merged, and the group column is kept inside the data.
* `cv_scenarios()` builds, in one call, the parameter-estimation and
  cross-validation data of five genomic prediction scenarios (single- /
  two-trait, one group / groups combined, one trait as a different trait per
  group), all validated on the same individuals and with the same file layout
  (covariates and the group column kept, rows with missing phenotypes kept).
  `export_scenarios()` writes them to `<scenario>/param_est_data/` and
  `<scenario>/cv_data/<trait>/<group>/<repeat>/<fold>/` with a chosen
  missing-value code.

# mintyr 0.2.2

## Bug fixes

* `top_perc()` no longer selects one record too few when `N * perc` is a
  whole number that floating-point arithmetic puts just below it (e.g. top
  29% of 100 records returned 28 instead of 29; also 57%, 58%, ...). The
  number selected is now documented as `floor(N * abs(perc))`.
* `nest_cv()` stops with a clear error when a non-nested column is called
  `id`, `id2`, `train_idx`, `validate_idx`, `train` or `validate`, instead of
  returning a table with two columns of the same name.
* `w2l_split()` stops when two groups would get the same list name because
  the key values contain `sep` (e.g. `"a_b" + "c"` and `"a" + "b_c"`);
  previously the duplicated names made a later `export_list()` fail.
* `import_csv()` / `import_xlsx()` with `combine = TRUE` stop with a clear
  message when a file / sheet already has a column named like `file_col`,
  `sheet_col` or `path_col`. `import_csv()` used to fail with an obscure
  `setcolorder()` error and `import_xlsx()` overwrote the column silently.
* `desc_stats()` stops with a clear message when a `by` column is named like
  a statistic (`n`, `mean`, `q25`, ...) instead of failing inside
  `setcolorder()`.
* `top_perc()` stops when a `by` column (or, with `keep_data = TRUE`, any
  kept column) is named `variable` / `value`, or a `by` column is named like
  a statistic; previously the column was renamed silently or the call failed.
* `format_digits()` and `desc_stats(fmt = )` show small negative values that
  round to zero as `"0.00"` instead of `"-0.00"`.
* `r2p_nest()` warns when `names_from` contains `NA` (those rows become a
  column named `NA`).

## Internal

* `DESCRIPTION`: the author is listed once (roles `aut`, `cre`, `cph`).
* The fusen flat files (`dev/flat_*.Rmd`), the sources of `R/` and
  `tests/`, are now in the repository; `dev/.gitignore` no longer ignores them.

# mintyr 0.2.1

## Bug fixes

* `import_xlsx()` / `import_csv()` with `combine = TRUE` no longer fail when
  a date column is empty in one sheet / file (read as logical `NA`) or holds
  text there: an empty column now takes the type it has elsewhere, and a
  column whose type genuinely differs between sources (date vs. text,
  number vs. text) is combined as text, with one warning naming the column
  and where each type occurs. Previously `rbindlist()` stopped with "Class
  attribute on column ... does not match", or turned numbers into text
  silently.
* `import_xlsx()` guesses column types from all rows instead of readxl's
  first 1000, so a column that is empty in the first 1000 rows (e.g. notes)
  is no longer read as logical with its later values lost. An explicit
  `guess_max` in `...` is still respected. Cost: a few percent of read time,
  no extra memory.

## Performance

* `import_xlsx(workers > 1)` hands sheets to whichever worker is free
  (`parLapplyLB()` on Windows; `mclapply(mc.preschedule = FALSE)` on
  Unix/macOS when there are few sheets), so one large sheet no longer holds
  up a worker while others sit idle.

# mintyr 0.2.0

## New features

* New `desc_stats()`: descriptive statistics by group (presets as in
  `rstatix::get_summary_stats()`, plus `cv`, `skew`, `kurt`, `ci_low` /
  `ci_high`), an optional total row (counts add up, statistics use all
  records), `min_n`, per-variable `digits`, `labels`, report-ready text via
  `fmt = "{mean} ± {sd}"` and a wide report layout (`shape = "wide"`).
  Computed column by column with data.table's grouped functions: about a
  second for a million records in 20,000 groups.
* `import_xlsx()` reads multi-row headers (`header_rows`, `header_sep`),
  using the merged cells stored in .xlsx files (`header_fill`), accepts
  sheet names in `sheet`, and can skip unreadable files / sheets
  (`on_error = "warn"`).
* `import_xlsx()` and `import_csv()` gain `path_col` to keep the full path of
  every source file, so that information in folder names (farm, year,
  batch) can be extracted with `get_path_info()`.

## Breaking changes

* `top_perc()` now computes its statistics with the same engine as
  `desc_stats()`: columns are lower case (`n`, `min`, `max`, `mean`,
  `median`, `sd`, `se`, `cv`), the CV is `NA` unless all selected values are
  positive, and a new `stats` argument chooses the statistics.

* `split_cv()` and `nest_cv()` no longer depend on 'rsample'. Folds are built
  with base R / 'data.table'. The `splits` column (rsample `rsplit` objects)
  is replaced by `train_idx` / `validate_idx` (row indices); `...` is no
  longer forwarded. New arguments `seed` (reproducible folds without
  disturbing the RNG stream), `materialize` (`FALSE` keeps only indices) and
  `out_type` (`"df"` returns `train` / `validate` as plain data.frames, e.g.
  for ASReml-R).
* `export_nest()` now returns the written file paths (invisibly) instead of a
  count, consistent with `export_list()` and `export_xlsx()`.
* `export_nest()` stops when the grouping columns do not identify rows
  uniquely (files would overwrite each other) or name unknown columns.
* `export_nest()` / `export_list()` write missing values as `NA` and do not
  quote fields by default (`na`, `quote` and `...` are passed to `fwrite()`).
* `r2p_nest()` gains `id`; it stops instead of silently returning counts
  when `id` + `names_from` do not identify rows uniquely.
* `get_path_info(rm_path = FALSE)` keeps the root (`/`, `C:/`, `//`).

## Unified argument names

The old argument names have been removed; code written for 0.1.x must be
updated (calls with old names now fail with "unused argument").

| Function(s) | Old | New |
|---|---|---|
| `nest_cv()`, `split_cv()`, `export_nest()`, `export_list()` | `nest_dt`, `split_dt` | `data` |
| `w2l_nest()`, `w2l_split()` | `cols2l` | `cols` |
| `c2p_nest()` | `cols2bind` | `cols` |
| `r2p_nest()` | `rows2bind`, `by` | `names_from`, `cols` |
| `export_nest()` | `nest_cols`, `group_cols` | `cols`, `by` |
| `top_perc()` | `trait` | `cols` |
| `w2l_nest()`, `w2l_split()`, `c2p_nest()`, `r2p_nest()` | `nest_type`, `split_type` | `out_type` |
| `export_nest()`, `export_list()` | `export_path` | `path` |
| `get_path_info()` | `paths` | `path` |
| `import_csv()`, `import_xlsx()` | `rbind` | `combine` |
| `import_csv()` | `rbind_label` | `file_col` |
| `import_xlsx()` | `show_excel_name`, `show_sheet_name` (logical) | `file_col`, `sheet_col` (column name, `NULL` to omit) |

## Bug fixes

* Fixed a bug in `export_xlsx()`.
* `w2l_nest()` / `w2l_split()` no longer turn the caller's data.frame into a
  data.table by reference.
* `w2l_split(sep = )` works on every data.table version.
* `split_cv()` / `export_list()` reject a single data.frame.
* `import_xlsx()`: tables returned by parallel workers get a valid
  self-reference; duplicated base names are warned about and made unique.
* `import_csv()`: dots in directory names are no longer taken for an
  extension.
* `export_list()` / `export_nest()` sanitise path components.
* `export_xlsx()` rejects `.xls`/`.xlsm` paths and sheets above Excel's row
  limit.
* `top_perc()` keeps groups too small to select any record (`N = 0`, with a
  warning); `format_digits()` validates `digits` before using it.

## Other

* Regression tests for all functions.

# mintyr 0.1.3

* removed `convert_nest()`.
* combined `get_filename()` and `get_path_segment()` to `get_path_info()`.
* add `export_xlsx()`.
* Focus on data.table and minimize external dependencies.

# mintyr 0.1.2

* Fixed bug in `convert_nest()`.

# mintyr 0.1.1

* Removed function `nedaps()` and `fires()` due to low usage.
* Removed example dataset `nedap` and `fire`.
* Fixed bug in `export_nest()`.

# mintyr 0.1.0

* Initial CRAN submission.
