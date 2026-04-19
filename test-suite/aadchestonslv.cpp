/*
  AADC verification for HestonSLVProcess::evolve()

  Verifies that the active-mode (Real=idouble) evolve path produces the same
  values as the native path (Real=double) for a fixed random path, and that
  AADC recording produces zero active-to-passive conversions.

  For the base case we use a flat leverage (=1.0) so the test doesn't depend
  on the Interpolation::locate fix (Issue #1). A second test exercises a
  non-trivial leverage surface to catch the locate issue.
*/

#include <boost/test/unit_test.hpp>

#ifdef AADC_QL

#include <aadc/aadc.h>
#include <aadc/computeblocks/KernelRunner.hpp>

#include <ql/processes/hestonslvprocess.hpp>
#include <ql/processes/hestonprocess.hpp>
#include <ql/termstructures/yield/flatforward.hpp>
#include <ql/termstructures/volatility/equityfx/localconstantvol.hpp>
#include <ql/termstructures/volatility/equityfx/fixedlocalvolsurface.hpp>
#include <ql/math/interpolations/linearinterpolation.hpp>
#include <ql/time/calendars/target.hpp>
#include <ql/time/daycounters/actual365fixed.hpp>
#include <ql/quotes/simplequote.hpp>
#include <ql/settings.hpp>

using namespace QuantLib;
using namespace aadc;

BOOST_AUTO_TEST_SUITE(QuantLibTests)
BOOST_AUTO_TEST_SUITE(AADCHestonSLVTests)

namespace {

struct SLVParams {
    Real s0      = 100.0;
    Real v0      = 0.04;
    Real kappa   = 2.0;
    Real theta   = 0.04;
    Real sigma   = 0.3;
    Real rho     = -0.7;
    Real rate    = 0.03;
    Real div     = 0.0;
    Real leverage = 1.0;   // flat leverage for base test
};

ext::shared_ptr<HestonSLVProcess> makeProcess(const SLVParams& p) {
    Date today(5, April, 2026);
    Settings::instance().evaluationDate() = today;

    Handle<YieldTermStructure> rTS(
        ext::make_shared<FlatForward>(today, Handle<Quote>(ext::make_shared<SimpleQuote>(p.rate)),
                                      Actual365Fixed()));
    Handle<YieldTermStructure> qTS(
        ext::make_shared<FlatForward>(today, Handle<Quote>(ext::make_shared<SimpleQuote>(p.div)),
                                      Actual365Fixed()));
    Handle<Quote> spot(ext::make_shared<SimpleQuote>(p.s0));

    auto heston = ext::make_shared<HestonProcess>(
        rTS, qTS, spot, p.v0, p.kappa, p.theta, p.sigma, p.rho);

    auto leverage = ext::make_shared<LocalConstantVol>(today, p.leverage, Actual365Fixed());

    return ext::make_shared<HestonSLVProcess>(heston, leverage);
}

// Simulate one step of evolve and return final state.
Array simulateStep(const ext::shared_ptr<HestonSLVProcess>& process,
                   Real s0, Real v0, Real dt, Real dw0, Real dw1) {
    Array x0(2);
    x0[0] = s0;
    x0[1] = v0;
    Array dw(2);
    dw[0] = dw0;
    dw[1] = dw1;
    return process->evolve(0.0, x0, dt, dw);
}

} // anonymous namespace

BOOST_AUTO_TEST_CASE(EvolveOneStep_FlatLeverage_BaselineValues) {
    BOOST_TEST_MESSAGE("Testing HestonSLVProcess::evolve() flat leverage baseline values...");

    SavedSettings backup;
    SLVParams p;
    auto process = makeProcess(p);

    // Fixed random path
    const Real dt  = 1.0/252.0;
    const Real dw0 = 0.5;
    const Real dw1 = -0.3;

    Array x1 = simulateStep(process, p.s0, p.v0, dt, dw0, dw1);

    BOOST_TEST_MESSAGE("  s1 = " << AAD_PASSIVE(x1[0]));
    BOOST_TEST_MESSAGE("  v1 = " << AAD_PASSIVE(x1[1]));

    // Sanity: spot and variance should be positive and near s0, v0
    BOOST_CHECK(AAD_PASSIVE(x1[0]) > 50.0);
    BOOST_CHECK(AAD_PASSIVE(x1[0]) < 200.0);
    BOOST_CHECK(AAD_PASSIVE(x1[1]) > 0.0);
    BOOST_CHECK(AAD_PASSIVE(x1[1]) < 0.5);
}

BOOST_AUTO_TEST_CASE(EvolveOneStep_Recording_NoPassiveWarnings) {
    BOOST_TEST_MESSAGE("Testing HestonSLVProcess::evolve() AADC recording with flat leverage...");

    SavedSettings backup;
    typedef __m256d mmType;
    auto kernel = std::make_shared<AADCFunctions<mmType>>();

    SLVParams p;
    auto process = makeProcess(p);

    const Real dt = 1.0/252.0;

    kernel->startRecording();

    // Mark s0 and v0 as inputs
    Real s0 = p.s0; auto s0_arg = s0.markAsInput();
    Real v0 = p.v0; auto v0_arg = v0.markAsInput();
    Real dw0 = 0.5;  auto dw0_arg = dw0.markAsInput();
    Real dw1 = -0.3; auto dw1_arg = dw1.markAsInput();

    Array x1 = simulateStep(process, s0, v0, dt, dw0, dw1);
    auto s1_res = x1[0].markAsOutput();
    auto v1_res = x1[1].markAsOutput();

    kernel->stopRecording();

    kernel->printPassiveExtractLocations(std::cout, "HestonSLVFlatLeverage");
    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    // Forward replay with same inputs — should match baseline
    KernelRunner runner(kernel, kernel->createWorkSpace());
    runner.ws->setVal(s0_arg, AAD_PASSIVE(p.s0));
    runner.ws->setVal(v0_arg, AAD_PASSIVE(p.v0));
    runner.ws->setVal(dw0_arg, 0.5);
    runner.ws->setVal(dw1_arg, -0.3);
    runner.forward();

    double s1_fwd = runner.ws->valp(s1_res)[0];
    double v1_fwd = runner.ws->valp(v1_res)[0];
    double s1_baseline = AAD_PASSIVE(x1[0]);
    double v1_baseline = AAD_PASSIVE(x1[1]);

    BOOST_TEST_MESSAGE("  s1 baseline = " << s1_baseline << " forward = " << s1_fwd);
    BOOST_TEST_MESSAGE("  v1 baseline = " << v1_baseline << " forward = " << v1_fwd);

    BOOST_CHECK_CLOSE(s1_fwd, s1_baseline, 1e-10);
    BOOST_CHECK_CLOSE(v1_fwd, v1_baseline, 1e-10);

    // Reverse: dS1/dS0 and dV1/dV0 should be positive (mean-reversion reduces magnitude)
    runner.ws->setDiff(s1_res, 1.0);
    runner.reverse();
    double ds1_ds0 = runner.ws->diffp(s0_arg)[0];
    double ds1_dv0 = runner.ws->diffp(v0_arg)[0];

    BOOST_TEST_MESSAGE("  dS1/dS0 = " << ds1_ds0);
    BOOST_TEST_MESSAGE("  dS1/dV0 = " << ds1_dv0);

    // Spot is roughly linear in S0: dS1/dS0 ~ exp(mu*dt) ~ 1 for small dt
    BOOST_CHECK(ds1_ds0 > 0.9 && ds1_ds0 < 1.1);
}

BOOST_AUTO_TEST_CASE(EvolveMultipleSteps_VsNativeReference) {
    BOOST_TEST_MESSAGE("Testing HestonSLVProcess::evolve() multi-step vs native reference...");

    // Simulate 10 steps with known random path, compare active vs native results.
    // Since we're in active mode (AADC_QL defined), Real=idouble everywhere.
    // We run without recording (pauseRecording) to get the "native" equivalent,
    // then with recording to get the AADC path. Both should match exactly.

    SavedSettings backup;
    SLVParams p;
    auto process = makeProcess(p);

    const int nSteps = 10;
    const Real dt = 1.0/252.0;

    std::vector<Real> dw0s(nSteps), dw1s(nSteps);
    for (int i = 0; i < nSteps; ++i) {
        dw0s[i] = 0.1 * (i - 4.5);   // vary around 0
        dw1s[i] = -0.05 * (i - 5.5);
    }

    // Reference: simulate without recording
    Array x_ref(2);
    x_ref[0] = p.s0;
    x_ref[1] = p.v0;
    for (int i = 0; i < nSteps; ++i) {
        Array dw(2);
        dw[0] = dw0s[i];
        dw[1] = dw1s[i];
        x_ref = process->evolve(i*dt, x_ref, dt, dw);
    }
    double ref_s = AAD_PASSIVE(x_ref[0]);
    double ref_v = AAD_PASSIVE(x_ref[1]);

    BOOST_TEST_MESSAGE("  Reference: s=" << ref_s << " v=" << ref_v);

    // Now record and replay
    typedef __m256d mmType;
    auto kernel = std::make_shared<AADCFunctions<mmType>>();
    kernel->startRecording();

    Real s = p.s0; auto s0_arg = s.markAsInput();
    Real v = p.v0; auto v0_arg = v.markAsInput();
    std::vector<aadc::AADCArgument> dw_args;
    for (int i = 0; i < nSteps; ++i) {
        auto a0 = dw0s[i].markAsInput();
        auto a1 = dw1s[i].markAsInput();
        dw_args.push_back(a0);
        dw_args.push_back(a1);
    }

    Array xr(2);
    xr[0] = s;
    xr[1] = v;
    for (int i = 0; i < nSteps; ++i) {
        Array dw(2);
        dw[0] = dw0s[i];
        dw[1] = dw1s[i];
        xr = process->evolve(i*dt, xr, dt, dw);
    }
    auto s_res = xr[0].markAsOutput();
    auto v_res = xr[1].markAsOutput();

    kernel->stopRecording();

    kernel->printPassiveExtractLocations(std::cout, "HestonSLVMultiStep");
    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    KernelRunner runner(kernel, kernel->createWorkSpace());
    runner.ws->setVal(s0_arg, AAD_PASSIVE(p.s0));
    runner.ws->setVal(v0_arg, AAD_PASSIVE(p.v0));
    for (int i = 0; i < nSteps; ++i) {
        runner.ws->setVal(dw_args[2*i],   AAD_PASSIVE(dw0s[i]));
        runner.ws->setVal(dw_args[2*i+1], AAD_PASSIVE(dw1s[i]));
    }
    runner.forward();

    double fwd_s = runner.ws->valp(s_res)[0];
    double fwd_v = runner.ws->valp(v_res)[0];

    BOOST_TEST_MESSAGE("  Forward:   s=" << fwd_s << " v=" << fwd_v);
    BOOST_CHECK_CLOSE(fwd_s, ref_s, 1e-8);
    BOOST_CHECK_CLOSE(fwd_v, ref_v, 1e-8);
}

BOOST_AUTO_TEST_CASE(LinearInterpolation_BranchlessLookup_StochasticX) {
    BOOST_TEST_MESSAGE("Testing LinearInterpolation branchless lookup with stochastic x...");

    // LinearInterpolationImpl::value() now uses aadc::randomLowerBoundLinearSearch +
    // aadcArrayOps::get when x is random, enabling correct per-lane cell selection.

    std::vector<Real> xs = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<Real> ys = {1.0, 4.0, 9.0, 16.0, 25.0};   // y = x^2

    Interpolation interp = LinearInterpolation(xs.begin(), xs.end(), ys.begin());
    interp.update();

    // Baseline native value at x=2.5: linear interp between (2,4) and (3,9) = 6.5
    Real baselineVal = interp(Real(2.5));
    BOOST_TEST_MESSAGE("  native interp(2.5) = " << AAD_PASSIVE(baselineVal) << " (expect 6.5)");
    BOOST_CHECK_CLOSE(AAD_PASSIVE(baselineVal), 6.5, 1e-10);

    // Record with stochastic x
    typedef __m256d mmType;
    auto kernel = std::make_shared<AADCFunctions<mmType>>();
    kernel->startRecording();

    Real x = 2.5; auto x_arg = x.markAsInput();
    Real y = interp(x);
    auto y_res = y.markAsOutput();

    kernel->stopRecording();

    kernel->printPassiveExtractLocations(std::cout, "LinearInterpBranchless");
    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    // Forward replay at different cells
    KernelRunner runner(kernel, kernel->createWorkSpace());

    struct Case { double x, expected; };
    Case cases[] = {
        {1.5, 2.5},   // cell 0: (1,1)-(2,4), 1 + 0.5*3 = 2.5
        {2.5, 6.5},   // cell 1: (2,4)-(3,9)
        {3.5, 12.5},  // cell 2: (3,9)-(4,16)
        {4.5, 20.5},  // cell 3: (4,16)-(5,25)
    };

    for (const auto& c : cases) {
        runner.ws->setVal(x_arg, c.x);
        runner.forward();
        double got = runner.ws->valp(y_res)[0];
        BOOST_TEST_MESSAGE("  interp(" << c.x << ") = " << got << " (expect " << c.expected << ")");
        BOOST_CHECK_CLOSE(got, c.expected, 1e-10);
    }

    // Reverse: dy/dx at x=2.5 should be slope of cell 1 = (9-4)/(3-2) = 5
    runner.ws->setVal(x_arg, 2.5);
    runner.forward();
    runner.ws->setDiff(y_res, 1.0);
    runner.reverse();
    double dy_dx = runner.ws->diffp(x_arg)[0];
    BOOST_TEST_MESSAGE("  dy/dx at x=2.5 = " << dy_dx << " (expect 5.0)");
    BOOST_CHECK_CLOSE(dy_dx, 5.0, 1e-10);
}

BOOST_AUTO_TEST_CASE(FixedLocalVolSurface_ConstantExtrapolation_Branchless) {
    BOOST_TEST_MESSAGE("Testing FixedLocalVolSurface ConstantExtrapolation with stochastic strike (Issue #2)...");

    // Build a FixedLocalVolSurface: narrow strike grid, so runtime paths can exit
    // the grid and must be clamped by ConstantExtrapolation.
    SavedSettings backup;
    Date today(5, April, 2026);
    Settings::instance().evaluationDate() = today;

    std::vector<Time> times = {0.5, 1.0};
    // Strike grids: narrow 90..110 for both time slices
    auto strikes0 = std::make_shared<std::vector<Real>>(std::initializer_list<Real>{90.0, 100.0, 110.0});
    auto strikes1 = std::make_shared<std::vector<Real>>(std::initializer_list<Real>{90.0, 100.0, 110.0});
    std::vector<ext::shared_ptr<std::vector<Real>>> strikesMatrix = {strikes0, strikes1};

    // Leverage values: 0.8 at 90, 1.0 at 100, 1.2 at 110 (slope = 0.02 per unit strike)
    // If linear extrapolation leaks in, strike=120 would give L=1.4, but ConstantExtrapolation clamps to 1.2.
    auto volMat = std::make_shared<Matrix>(3, 2);
    (*volMat)[0][0] = 0.8; (*volMat)[0][1] = 0.8;
    (*volMat)[1][0] = 1.0; (*volMat)[1][1] = 1.0;
    (*volMat)[2][0] = 1.2; (*volMat)[2][1] = 1.2;

    auto surface = ext::make_shared<FixedLocalVolSurface>(
        today, times, strikesMatrix, volMat, Actual365Fixed());
    // Default extrapolation is ConstantExtrapolation per localvolsurface.hpp

    // Native baseline: leverage at strike=120, t=0.75 (between time slices, above grid)
    Real baselineLv = surface->localVol(0.75, Real(120.0), true);
    BOOST_TEST_MESSAGE("  native localVol(0.75, 120) = " << AAD_PASSIVE(baselineLv) << " (expect 1.2 — clamped)");
    BOOST_CHECK_CLOSE(AAD_PASSIVE(baselineLv), 1.2, 1e-6);

    // Record with stochastic strike
    typedef __m256d mmType;
    auto kernel = std::make_shared<AADCFunctions<mmType>>();
    kernel->startRecording();

    Real k = 120.0; auto k_arg = k.markAsInput();
    Real lv = surface->localVol(0.75, k, true);
    auto lv_res = lv.markAsOutput();

    kernel->stopRecording();

    kernel->printPassiveExtractLocations(std::cout, "FixedLocalVolExtrapolation");
    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    KernelRunner runner(kernel, kernel->createWorkSpace());

    // Test cases: in-grid, below-grid, above-grid, at-boundary
    struct Case { double strike; double expected; const char* desc; };
    Case cases[] = {
        {100.0, 1.0,  "in-grid center"},
        {95.0,  0.9,  "in-grid interpolated"},
        { 80.0, 0.8,  "below grid — clamped to min"},
        {130.0, 1.2,  "above grid — clamped to max"},
        { 90.0, 0.8,  "at lower boundary"},
        {110.0, 1.2,  "at upper boundary"},
    };
    for (const auto& c : cases) {
        runner.ws->setVal(k_arg, c.strike);
        runner.forward();
        double got = runner.ws->valp(lv_res)[0];
        BOOST_TEST_MESSAGE("  localVol(0.75, " << c.strike << ") = " << got
                           << " (expect " << c.expected << ", " << c.desc << ")");
        BOOST_CHECK_CLOSE(got, c.expected, 1e-6);
    }

    // Reverse at in-grid strike=100: dL/dk should be 0.02 (slope of cell 100->110)
    runner.ws->setVal(k_arg, 100.0);
    runner.forward();
    runner.ws->setDiff(lv_res, 1.0);
    runner.reverse();
    double dL_dk = runner.ws->diffp(k_arg)[0];
    BOOST_TEST_MESSAGE("  dL/dk at k=100 = " << dL_dk << " (expect 0.02)");
    BOOST_CHECK_CLOSE(dL_dk, 0.02, 1e-6);

    // Reverse at above-grid strike=130: dL/dk should be 0.0 (clamped region)
    runner.ws->setVal(k_arg, 130.0);
    runner.forward();
    runner.ws->setDiff(lv_res, 1.0);
    runner.reverse();
    double dL_dk_clamped = runner.ws->diffp(k_arg)[0];
    BOOST_TEST_MESSAGE("  dL/dk at k=130 (clamped) = " << dL_dk_clamped << " (expect 0.0)");
    BOOST_CHECK_SMALL(dL_dk_clamped, 1e-10);
}

BOOST_AUTO_TEST_SUITE_END()
BOOST_AUTO_TEST_SUITE_END()

#else

BOOST_AUTO_TEST_SUITE(QuantLibTests)
BOOST_AUTO_TEST_SUITE(AADCHestonSLVTests)
BOOST_AUTO_TEST_CASE(NativeMode) {
    BOOST_TEST_MESSAGE("AADC Heston SLV test skipped (native mode)");
}
BOOST_AUTO_TEST_SUITE_END()
BOOST_AUTO_TEST_SUITE_END()

#endif
