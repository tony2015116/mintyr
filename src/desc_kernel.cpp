// Grouped descriptive statistics for .desc_engine() (R/resolve_cols.R).
//
// The values of one column are copied, group after group, into one buffer that
// is reused for every column; each group is then a contiguous block that is
// summarised in place. Order statistics use partial selection
// (std::nth_element) instead of a full sort. Single-threaded, no dependency
// besides R itself.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#define R_NO_REMAP
#include <R.h>
#include <Rinternals.h>
#include <R_ext/Rdynload.h>

namespace {

// Bits of `what`: the statistics to compute (see .desc_engine()).
enum { RANGE = 1, MEAN_SD = 2, SKEW_KURT = 4, MEDIAN = 8, MAD = 16 };

// Slots of the returned list.
enum { N, N_MISS, MIN, MAX, MEAN, SD, SKEW, KURT, MED, MADEV, QUANT, N_SLOTS };

// Read-only view of a numeric column (integer, double or bit64::integer64).
class Column {
 public:
  explicit Column(SEXP x)
      : int_(TYPEOF(x) == INTSXP ? INTEGER(x) : nullptr),
        dbl_(TYPEOF(x) == REALSXP ? REAL(x) : nullptr),
        is_int64_(Rf_inherits(x, "integer64")) {}

  // Stores value i in `out`; returns false if it is missing (NA / NaN).
  bool get(R_xlen_t i, double& out) const {
    if (int_) {
      out = int_[i];
      return int_[i] != NA_INTEGER;
    }
    if (is_int64_) {                       // 64-bit integers stored as doubles
      std::int64_t v;
      std::memcpy(&v, dbl_ + i, sizeof v);
      out = static_cast<double>(v);
      return v != INT64_MIN;
    }
    out = dbl_[i];
    return !ISNAN(out);
  }

 private:
  const int* int_;
  const double* dbl_;
  bool is_int64_;
};

// Puts the order statistics pos[lo..hi) (sorted, unique) of v[first..last) in
// place, halving the range around the middle one each time.
void select_positions(double* v, int first, int last, const int* pos, int lo, int hi) {
  if (lo >= hi || last - first < 2) return;
  const int mid = lo + (hi - lo) / 2;
  std::nth_element(v + first, v + pos[mid], v + last);
  select_positions(v, first, pos[mid], pos, lo, mid);
  select_positions(v, pos[mid] + 1, last, pos, mid + 1, hi);
}

// Middle of n values; the middle position(s) must already be in place.
double middle(const double* v, int n) {
  const double a = v[(n - 1) / 2], b = v[n / 2];
  return a == b ? a : (a + b) / 2;         // a == b keeps -Inf / Inf
}

// Type-7 quantile position (as stats::quantile()): 0-based lower position and
// the fraction of the way to the next value.
int quantile_position(int n, double p, double& frac) {
  const double h = (n - 1) * p + 1;        // 1-based, rounds like the R formula
  const double lo = std::floor(h);
  frac = h - lo;
  return static_cast<int>(lo) - 1;
}

double quantile7(const double* v, int n, double p) {
  double frac;
  const int lo = quantile_position(n, p, frac);
  const double a = v[lo];
  if (frac == 0 || a == v[lo + 1]) return a;
  const double b = v[lo + 1];
  if (R_FINITE(a) && R_FINITE(b)) return a + frac * (b - a);
  return (1 - frac) * a + frac * b;
}

double median_abs_dev(double* v, int n, double med) {
  if (!R_FINITE(med)) return NA_REAL;      // Inf - Inf is undefined
  for (int i = 0; i < n; ++i) v[i] = std::fabs(v[i] - med);
  int pos[2] = {(n - 1) / 2, n / 2};
  select_positions(v, 0, n, pos, 0, pos[0] == pos[1] ? 1 : 2);
  return 1.4826 * middle(v, n);
}

struct Moments { double mean, sd, skew, kurt; };

// Mean with a second correction pass (as base::mean()), sample SD, adjusted
// Fisher-Pearson skewness G1 and excess kurtosis G2 (as SAS, SPSS, Excel).
Moments moments(const double* v, int n, bool higher) {
  Moments out = {NA_REAL, NA_REAL, NA_REAL, NA_REAL};
  long double sum = 0;
  for (int i = 0; i < n; ++i) sum += v[i];
  long double mu = sum / n;
  if (R_FINITE(static_cast<double>(mu))) {
    long double corr = 0;
    for (int i = 0; i < n; ++i) corr += v[i] - mu;
    mu += corr / n;
  }
  out.mean = static_cast<double>(mu);
  if (n < 2) return out;

  // Equal values have no spread; rounding in `mu` must not pretend otherwise.
  bool constant = R_FINITE(v[0]);
  for (int i = 1; constant && i < n; ++i) constant = v[i] == v[0];
  if (constant) {
    out.sd = 0;
    return out;
  }

  long double s2 = 0, s3 = 0, s4 = 0;
  if (higher) {
    for (int i = 0; i < n; ++i) {
      const long double d = v[i] - mu, d2 = d * d;
      s2 += d2;
      s3 += d2 * d;
      s4 += d2 * d2;
    }
  } else {
    for (int i = 0; i < n; ++i) {
      const long double d = v[i] - mu;
      s2 += d * d;
    }
  }
  out.sd = static_cast<double>(std::sqrt(s2 / (n - 1)));
  if (!higher) return out;

  const double k = n;
  const double m2 = static_cast<double>(s2) / k;
  if (!R_FINITE(m2) || m2 <= 0) return out;
  if (n >= 3)
    out.skew = static_cast<double>(s3) / k / std::pow(m2, 1.5) *
               std::sqrt(k * (k - 1)) / (k - 2);
  if (n >= 4)
    out.kurt = ((k + 1) * (static_cast<double>(s4) / k / (m2 * m2) - 3) + 6) *
               (k - 1) / ((k - 2) * (k - 3));
  return out;
}

}  // namespace

// cols   : list of numeric columns of equal length
// group  : integer group number (1..n_groups) of every row, or NULL (one group)
// probs  : probabilities for the quantile slot
// what   : bit mask, see the enum above
// na_rm  : if false, groups containing a missing value get NA statistics
// Returns a list of vectors ordered by column, then group (the quantile slot:
// by probability, column, group). Slots that were not requested are empty.
extern "C" SEXP desc_kernel(SEXP cols, SEXP group, SEXP n_groups, SEXP probs,
                            SEXP what_, SEXP na_rm_) {
  const int n_cols = Rf_length(cols), n_grp = Rf_asInteger(n_groups);
  const int n_probs = Rf_length(probs), what = Rf_asInteger(what_);
  const bool na_rm = Rf_asLogical(na_rm_) == TRUE;
  const int* grp = Rf_isNull(group) ? nullptr : INTEGER(group);
  const double* prob = REAL(probs);
  const R_xlen_t n_rows = n_cols ? Rf_xlength(VECTOR_ELT(cols, 0)) : 0;
  const R_xlen_t n_out = static_cast<R_xlen_t>(n_grp) * n_cols;
  const bool need_mid = (what & (MEDIAN | MAD)) != 0;
  const bool need_moments = (what & (MEAN_SD | SKEW_KURT)) != 0;

  const char* names[] = {"n", "n_miss", "min", "max", "mean", "sd", "skew", "kurt",
                         "median", "mad", "quantile", ""};
  SEXP out = PROTECT(Rf_mkNamed(VECSXP, names));
  const bool wanted[N_SLOTS] = {true, true, (what & RANGE) != 0, (what & RANGE) != 0,
                                need_moments, need_moments, (what & SKEW_KURT) != 0,
                                (what & SKEW_KURT) != 0, (what & MEDIAN) != 0,
                                (what & MAD) != 0, n_probs > 0};
  double* slot[N_SLOTS] = {};
  for (int s = 0; s < N_SLOTS; ++s) {
    const R_xlen_t len = !wanted[s] ? 0 : s == QUANT ? n_out * n_probs : n_out;
    SET_VECTOR_ELT(out, s, Rf_allocVector(s <= N_MISS ? INTSXP : REALSXP, len));
    if (s > N_MISS) {
      slot[s] = REAL(VECTOR_ELT(out, s));
      std::fill(slot[s], slot[s] + len, NA_REAL);
    }
  }
  int* n_ok = INTEGER(VECTOR_ELT(out, N));
  int* n_na = INTEGER(VECTOR_ELT(out, N_MISS));
  std::fill(n_ok, n_ok + n_out, 0);
  std::fill(n_na, n_na + n_out, 0);

  // R_alloc() memory is released by R, also after a user interrupt.
  double* buf = reinterpret_cast<double*>(R_alloc(n_rows + 1, sizeof(double)));
  R_xlen_t* start = reinterpret_cast<R_xlen_t*>(R_alloc(n_grp + 1, sizeof(R_xlen_t)));
  int* pos = reinterpret_cast<int*>(R_alloc(2 * n_probs + 2, sizeof(int)));

  for (int k = 0; k < n_cols; ++k) {
    R_CheckUserInterrupt();
    const Column x(VECTOR_ELT(cols, k));
    int* cnt = n_ok + static_cast<R_xlen_t>(k) * n_grp;
    int* miss = n_na + static_cast<R_xlen_t>(k) * n_grp;
    double val;

    // 1. Gather the non-missing values group by group.
    if (!grp) {
      R_xlen_t w = 0;
      for (R_xlen_t i = 0; i < n_rows; ++i)
        if (x.get(i, val)) buf[w++] = val;
      cnt[0] = static_cast<int>(w);
      miss[0] = static_cast<int>(n_rows - w);
      start[0] = 0;
    } else {
      for (R_xlen_t i = 0; i < n_rows; ++i)
        ++(x.get(i, val) ? cnt : miss)[grp[i] - 1];
      R_xlen_t at = 0;
      for (int g = 0; g < n_grp; ++g) {
        start[g] = at;
        at += cnt[g];
      }
      for (R_xlen_t i = 0; i < n_rows; ++i)
        if (x.get(i, val)) buf[start[grp[i] - 1]++] = val;
      for (int g = 0; g < n_grp; ++g) start[g] -= cnt[g];
    }

    // 2. Summarise every block.
    for (int g = 0; g < n_grp; ++g) {
      const int n = cnt[g];
      const R_xlen_t o = static_cast<R_xlen_t>(k) * n_grp + g;
      if (!na_rm) {
        cnt[g] += miss[g];                 // `n` counts all values
        if (miss[g]) continue;
      }
      if (n == 0) continue;
      double* v = buf + start[g];

      if (what & RANGE) {
        const auto mm = std::minmax_element(v, v + n);
        slot[MIN][o] = *mm.first;
        slot[MAX][o] = *mm.second;
      }
      if (need_moments) {
        const Moments m = moments(v, n, (what & SKEW_KURT) != 0);
        slot[MEAN][o] = m.mean;
        slot[SD][o] = m.sd;
        if (what & SKEW_KURT) {
          slot[SKEW][o] = m.skew;
          slot[KURT][o] = m.kurt;
        }
      }
      // From here on the block is reordered.
      if (n_probs || need_mid) {
        int n_pos = 0;
        if (need_mid) {
          pos[n_pos++] = (n - 1) / 2;
          pos[n_pos++] = n / 2;
        }
        for (int p = 0; p < n_probs; ++p) {
          double frac;
          const int lo = quantile_position(n, prob[p], frac);
          pos[n_pos++] = lo;
          if (lo + 1 < n) pos[n_pos++] = lo + 1;
        }
        std::sort(pos, pos + n_pos);
        n_pos = static_cast<int>(std::unique(pos, pos + n_pos) - pos);
        select_positions(v, 0, n, pos, 0, n_pos);
        for (int p = 0; p < n_probs; ++p)
          slot[QUANT][p * n_out + o] = quantile7(v, n, prob[p]);
        if (need_mid) {
          const double med = middle(v, n);
          if (what & MEDIAN) slot[MED][o] = med;
          if (what & MAD) slot[MADEV][o] = median_abs_dev(v, n, med);
        }
      }
    }
  }
  UNPROTECT(1);
  return out;
}

static const R_CallMethodDef call_methods[] = {
  {"desc_kernel", reinterpret_cast<DL_FUNC>(&desc_kernel), 6},
  {nullptr, nullptr, 0}
};

extern "C" void R_init_mintyr(DllInfo* dll) {
  R_registerRoutines(dll, nullptr, call_methods, nullptr, nullptr);
  R_useDynamicSymbols(dll, FALSE);
  R_forceSymbols(dll, TRUE);
}
