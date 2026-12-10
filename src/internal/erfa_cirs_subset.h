#ifndef TAIYIN_INTERNAL_ERFA_CIRS_SUBSET_H
#define TAIYIN_INTERNAL_ERFA_CIRS_SUBSET_H

#include "taiyin/time.h"

namespace taiyin {
namespace internal {

void erfa_nut00a(const SplitJulianDate& jd_tt, double* dpsi, double* deps);
void erfa_nut06a(const SplitJulianDate& jd_tt, double* dpsi, double* deps);
void erfa_xys06a(const SplitJulianDate& jd_tt, double* x, double* y, double* s);
void erfa_pfw06(const SplitJulianDate& jd_tt, double* gamb, double* phib, double* psib, double* epsa);
void erfa_fw2m(double gamb, double phib, double psi, double eps, double rm[3][3]);
void erfa_nut80(const SplitJulianDate& tt, double* dp, double* de);
double erfa_obl80(const SplitJulianDate& tt);
double erfa_obl00(const SplitJulianDate& tt);
void erfa_bp00(const SplitJulianDate& tt, double rbp[3][3], double* eps);
double erfa_ee94(const SplitJulianDate& tt);
double erfa_eect00(const SplitJulianDate& tt);
double erfa_gmst82(const SplitJulianDate& ut1);
double erfa_gmst00(const SplitJulianDate& ut1, const SplitJulianDate& tt);
double erfa_s06(const SplitJulianDate& tt, double x, double y);
double erfa_era00(const SplitJulianDate& ut1);
double erfa_eors(double rnpb[3][3], double s);
void erfa_delaunay(double centuries, double fa[5]);

}  // namespace internal
}  // namespace taiyin

#endif
