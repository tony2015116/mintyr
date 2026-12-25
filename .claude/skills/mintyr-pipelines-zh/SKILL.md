---
name: mintyr-pipelines-zh
description: （中文版）用 R 包 mintyr 处理分组/嵌套数据：批量导入 Excel/CSV、按性状×分组重塑嵌套、组内 k 折交叉验证、描述统计、导出为 HIBLUP/DMU/ASReml 输入文件。Use for mintyr or grouped breeding-data pipelines in R.
---

# mintyr 分组数据流程

mintyr（≥ 0.2.1）是基于 data.table 的 R 包，把“多分组 × 多变量”数据的常见循环封装成一组函数：

```
文件 ─► 导入 ─► 重塑与嵌套 ─► 交叉验证 / 描述统计 ─► 导出 ─► 文件
```

适用场景：用户上传多个 Excel/CSV 需要合并清洗；按性状/品种/场分别建模；组内交叉验证；按组出描述统计表（如“均值 ± 标准差”）；为 HIBLUP、DMU、ASReml-R 准备表型文件；按原文件/工作表结构写回。

## 1. 准备环境（每个会话先做）

先检查：

```bash
Rscript -e 'library(mintyr); cat(as.character(packageVersion("mintyr")))'
```

能输出 0.2.1 或更高版本就跳到第 2 步。否则按顺序尝试：

1. **能访问 CRAN 时**：`Rscript -e 'install.packages("mintyr", repos = "https://cloud.r-project.org")'`，装完再执行一次上面的检查；如果 CRAN 上的版本仍低于 0.2.1，改用第 2 种方式从 GitHub 安装。
2. **CRAN 被拦截、但 apt 和 GitHub 可用时（Ubuntu/Debian 沙箱常见）**：
   ```bash
   export DEBIAN_FRONTEND=noninteractive
   apt-get update -qq
   apt-get install -y -qq --no-install-recommends r-base-core r-cran-data.table r-cran-readxl r-cran-writexl
   git clone --depth 1 https://github.com/tony2015116/mintyr /tmp/mintyr-src
   R CMD INSTALL --no-docs /tmp/mintyr-src
   ```
   apt 安装需要几分钟，命令超时要设长一些。
3. 都不行时，告诉用户当前环境无法安装 R 包，需要放行 CRAN 或 GitHub 的网络访问；不要用别的包手写替代逻辑冒充 mintyr 的结果。

运行 R 脚本时设置 `LANG=C.UTF-8`（或 `Sys.setlocale("LC_CTYPE", "C.UTF-8")`），否则中文和 `±` 会显示成转义字符。

## 2. 工作方式

- 把 R 代码写成脚本文件（如 `analysis.R`），用 `Rscript analysis.R` 运行；需要交付时把脚本一起交给用户，方便复现。
- 处理用户上传的文件时，先复制到工作目录再处理，不要修改原件。
- 先用 `str()` / `names()` / `head()` 看清列名和类型，再决定 `cols` 和 `by`。列名不确定时问用户，不要猜性状列。
- 结果表用 `export_xlsx()` 或 `fwrite()` 写成文件交付，并在回复里用一两句话说明结果。

## 3. 通用参数约定

| 参数 | 含义 |
|---|---|
| `data` | 输入表或列表，函数不会原地修改 |
| `cols` | 要处理的列，列名或列号均可 |
| `by` | 分组列 |
| `out_type` | `"dt"`（data.table，默认）或 `"df"`（data.frame，ASReml-R 需要） |
| `path` | 输出位置，不存在的文件夹会自动创建 |
| `seed` | 交叉验证可复现，不影响全局随机数 |

0.1.x 的旧参数名（`cols2l`、`cols2bind`、`nest_dt`、`group_cols`、`rows2bind` 等）已移除，不要使用。交叉验证结果没有 `splits` 列，而是 `train_idx` / `validate_idx` 和 `train` / `validate`。

## 4. 按任务选函数

### 导入

```r
import_xlsx(file, combine = TRUE, sheet = NULL, skip = 0, header_rows = 1,
            header_sep = "_", header_fill = "auto", file_col = "excel_name",
            sheet_col = "sheet_name", path_col = NULL, workers = 1,
            verbose = FALSE, on_error = "stop", ...)
import_csv(file, combine = TRUE, file_col = "_file", path_col = NULL,
           full_path = FALSE, keep_ext = FALSE, ...)
```

- 读入所有工作簿的所有工作表，自动加来源列 `excel_name` / `sheet_name`。
- 有标题行时用 `skip = 1`；表头占两行（有合并单元格）时用 `header_rows = 2`。
- 文件中可能有坏文件时用 `on_error = "warn"`，跳过并给出一条警告。
- 文件夹名带信息（场/年份/批次）时：`path_col = "file_path"`，再用 `get_path_info(file_path, n = -3)` 等提取。
- 同一列在不同表里类型不一致时会合并为文本并给出警告，要把警告转告用户。

### 重塑与嵌套

```r
w2l_nest(data, cols = NULL, by = NULL, out_type = "dt")       # -> name | by... | data(列表列)
w2l_split(data, cols = NULL, by = NULL, out_type = "dt", sep = "_")  # -> 命名列表 "mpg_0" ...
c2p_nest(data, cols, by = NULL, pairs_n = 2, sep = "-", out_type = "dt")  # 变量两两组合 -> value1, value2
r2p_nest(data, names_from, cols, out_type = "dt", id = NULL)  # 同一性状在不同环境并排，按 id 对齐
```

- 长表的数值列统一叫 `value`，性状名在 `name` 列。
- `r2p_nest()` 一定要显式给 `id`；`id + names_from` 不唯一时会报错，这时应向用户说明重复记录。

### 交叉验证

```r
nest_cv(data, v = 10, repeats = 1, strata = NULL, breaks = 4, pool = 0.1,
        seed = NULL, materialize = TRUE, out_type = "dt")   # 输入嵌套表
split_cv(...)                                                # 同参数，输入表的列表
```

始终设置 `seed`。数据很大时用 `materialize = FALSE`，只保留行号。典型用法：

```r
nested <- w2l_nest(dat, cols = c("adg", "bf"), by = "breed")
cv <- nest_cv(nested, v = 5, seed = 2026)
cv[, r := mapply(function(tr, va) {
  fit <- lm(value ~ sex + parity, data = tr)
  cor(predict(fit, va), va$value)
}, train, validate)]
cv[, .(mean_r = mean(r), sd_r = sd(r)), by = .(name, breed)]
```

**在同一批个体上比较模型**（mintyr >= 0.2.3；单性状 vs 两性状、单群体 vs 合并群体）：只建一张折表并反复使用，不要对每个性状分别调用 `nest_cv()`（那样各性状的折不同）。

```r
cv_folds(data, id, by = NULL, v = 5, repeats = 1, strata = NULL, seed = NULL)   # -> by | id | rep | fold
apply_folds(data, folds, ref = "none", out_type = "dt")   # ref = "others"：训练集加入其他群体全部记录
cv_scenarios(data, cols, id, group, folds = NULL, v = 5, repeats = 1, seed = NULL,
             scenarios = c("st_sp", "st_mp", "mt_sp", "mt_mp", "mt_bt"))
export_scenarios(x, path, dirs = NULL, na = ".")   # <dir>/param_est_data, <dir>/cv_data/<性状>/<群体>/<重复>/<折>/
```

```r
folds <- cv_folds(phe, id = "id", by = "herd", v = 5, repeats = 10, seed = 123)
cv_st <- apply_folds(w2l_nest(phe, cols = c("adg", "bf")), folds)                 # 群体内
cv_mt <- apply_folds(c2p_nest(phe, cols = c("adg", "bf")), folds, ref = "others") # 加入另一群体
sc <- cv_scenarios(phe, cols = c("adg", "bf", "fcr"), id = "id", group = "herd", folds = folds)
export_scenarios(sc, path = "gblup_runs", na = ".")
```

- 结果列为 `rep` / `fold`（不是 `id` / `id2`），个体号列叫 `id` 也没问题。
- 汇总准确性：每个重复先对各折取平均，再报告各重复的均值 ± SD；模型间按重复配对比较，不要把 50 折当作独立样本。
- 完整流程（折表、场景、导出、准确性汇总）：https://tony2015116.github.io/mintyr/articles/genomic-evaluation-zh.html
- `mt_bt` 保留全部协变量，并把性状按群体水平拆成多列（`r2p_nest()` 只保留 ID）。

### 描述统计

```r
desc_stats(data, cols = NULL, by = NULL, stats = "{mean} ± {sd}", names_from = "variable", ...)
```

自 mintyr 0.2.4 起默认返回**宽表**（0.2.3 默认是长格式和 `type = "common"`）。`cols`、`by`、`names_from` 都可写列名或列号。

- 报告表：`desc_stats(d, c("adg", "bf"), "farm")` 得到带合计行的均值 ± SD。其他文本：`"{mean:1} ({n})"`、`"{cv:1%}"`、`"{median:1} [{q1:1}, {q3:1}]"`；`{sd:1}` 指定小数位。
- 数值（不四舍五入、无合计）：`stats = c("n", "mean", "sd", "q2.5")`，或一个预设：`"common"`、`"full"`、`"mean_sd"`、`"mean_se"`、`"mean_ci"`、`"median_iqr"`、`"median_mad"`、`"robust"`、`"five_number"`。
- `names_from = "farm"`：各组在列、变量在行；两个分组列时自动填小计。`names_from = NULL`：长格式。
- 统计记录数（不需要 `cols`）：`stats = "count"` 或 `"{count} ({prop_row:1%})"`，配合 `by = c("farm", "sex"), names_from = "sex"`；另有 `prop_col`、`prop_all`。`n` 是变量的非缺失数，`count` 是全部记录数。
- 其他选项按名称写：`total`、`total_label`、`digits = c(2, adg = 0)`、`labels = c(adg = "日增重 (g)")`、`min_n = 3`、`conf_level`、`na_rm`、`sep`、`out_type`。旧参数 `type`、`fmt`、`probs`、`shape` 仍可用。

```r
top_perc(data, perc, cols, by = NULL, keep_data = FALSE,
         stats = c("n","min","max","mean","median","sd","se","cv"))  # perc = 0.1 前10%，-0.1 后10%
format_digits(data, cols = NULL, digits = 2, percentage = FALSE, nan_as_na = FALSE)
```

### 导出

```r
export_xlsx(data, path, file_col = "excel_name", sheet_col = "sheet_name",
            sheet_name = "Sheet1", drop_cols = TRUE, overwrite = TRUE, verbose = FALSE)
export_nest(data, by = NULL, cols = NULL, path = tempdir(), file_type = "txt",
            na = "NA", quote = FALSE, ...)   # path/<by1>/<by2>/<列名>.txt
export_list(data, path = tempdir(), file_type = "txt", na = "NA", quote = FALSE, ...)
```

- 带 `excel_name` / `sheet_name` 的表交给 `export_xlsx()` 会写回原文件和工作表结构；列表加 `path = "out.xlsx"` 得到一个工作簿，每个元素一张表。
- 先删掉 `path_col` 生成的路径列，再 `export_xlsx()`。
- 三个导出函数都（不可见地）返回写出的文件路径，用它列出交付的文件。

育种软件输入文件：

```r
export_nest(nested, path = "hiblup_runs")                                   # HIBLUP：有表头，NA
export_nest(nested, path = "dmu_runs", na = "-9999", col.names = FALSE)     # DMU：数值缺失码，无表头
cv <- nest_cv(nested, v = 5, seed = 1, out_type = "df")                     # ASReml-R：data.frame
```

### 工具函数

```r
get_path_info(path, n = NULL, rm_extension = TRUE, rm_path = TRUE)
# p <- "D:/data/farmA/2025/pigs.xlsx"
# get_path_info(p) -> "pigs"；n = 1 -> "data"（盘符不算一段）；n = -3 -> "farmA"；n = c(-3, -2) -> "farmA/2025"
mintyr_examples("xlsx"); mintyr_example("xlsx_test1.xlsx")   # 包自带示例文件
```

## 5. 交付前检查

- 核对行数：导入后总行数应等于各文件行数之和；嵌套后各组行数之和应等于原数据。
- 自 0.2.2 起，列名冲突会直接报错（例如 `nest_cv()` 的分组列名为 `id`、`train`、`validate`，`desc_stats()` / `top_perc()` 的 `by` 列与统计量同名或名为 `variable` / `value`，或导入时已有 `excel_name` 列）。应重命名该列，或换一个 `file_col` / `sep`，并告诉用户改了什么。
- 把 mintyr 给出的警告（类型合并、跳过的文件、重复 id 等）原样转告用户。
- 打开导出的文件确认列和缺失值写法符合目标软件要求。
- 不确定某个参数行为时，用 `?函数名` 或 `args(函数名)` 查本机安装版本的文档，不要凭记忆。

参考：速查表 https://tony2015116.github.io/mintyr/cheatsheet-zh.html ，函数文档 https://tony2015116.github.io/mintyr/reference/
