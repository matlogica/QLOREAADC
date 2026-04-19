/*
  AADC test: par rate sensitivities through bootstrapped yield curve.

  Verifies the full chain: par swap rates (AADC inputs) → bootstrap →
  discount factors → swap par rate computation → AADC reverse pass
  produces correct d(par_rate)/d(input_rate) matching FD bump-and-revalue.

  This is the core "par rate conversion" test — a precursor to full
  Bermudan swaption par rate sensitivities (which additionally requires
  LGM calibration + PDE pricing available in QuantExt).
*/

#include <boost/test/unit_test.hpp>

#ifdef AADC_QL

#include <aadc/aadc.h>
#include <aadc/computeblocks/KernelRunner.hpp>

#include <ql/indexes/ibor/euribor.hpp>
#include <ql/instruments/vanillaswap.hpp>
#include <ql/instruments/makevanillaswap.hpp>
#include <ql/quotes/simplequote.hpp>
#include <ql/settings.hpp>
#include <ql/termstructures/yield/piecewiseyieldcurve.hpp>
#include <ql/termstructures/yield/ratehelpers.hpp>
#include <ql/time/calendars/target.hpp>
#include <ql/time/daycounters/actual360.hpp>
#include <ql/time/daycounters/thirty360.hpp>
#include <ql/pricingengines/swap/discountingswapengine.hpp>
#include <ql/cashflows/iborcoupon.hpp>

using namespace QuantLib;
using namespace aadc;

BOOST_AUTO_TEST_SUITE(QuantLibTests)
BOOST_AUTO_TEST_SUITE(AADCParRateTests)

namespace {

struct CurveSetup {
    Calendar calendar = TARGET();
    Natural settlementDays = 2;
    Date today;
    Date settlement;

    // Input par rates (in percent)
    std::vector<Real> depositRates;
    std::vector<Real> swapRates;

    // AADC arguments for each input
    std::vector<AADCArgument> depositArgs;
    std::vector<AADCArgument> swapArgs;

    // Bootstrapped curve
    ext::shared_ptr<YieldTermStructure> curve;
    ext::shared_ptr<IborIndex> euribor;

    CurveSetup() {
        today = calendar.adjust(Date(6, April, 2026));
        Settings::instance().evaluationDate() = today;
        settlement = calendar.advance(today, settlementDays, Days);
    }

    void buildCurve(bool markInputs) {
        // 5 deposits + 5 swaps = 10 input par rates
        Period depositTenors[] = {1*Months, 3*Months, 6*Months};
        Period swapTenors[] = {1*Years, 2*Years, 5*Years, 10*Years, 20*Years};

        if (depositRates.empty()) {
            depositRates = {3.50, 3.60, 3.70};
            swapRates = {3.80, 3.90, 4.10, 4.30, 4.50};
        }

        if (markInputs) {
            depositArgs.clear();
            swapArgs.clear();
            for (auto& r : depositRates)
                depositArgs.push_back(r.markAsInput());
            for (auto& r : swapRates)
                swapArgs.push_back(r.markAsInput());
        }

        // Build rate helpers
        std::vector<ext::shared_ptr<RateHelper>> helpers;
        for (Size i = 0; i < 3; ++i) {
            helpers.push_back(ext::make_shared<DepositRateHelper>(
                depositRates[i] / Real(100.0),
                depositTenors[i], settlementDays, calendar,
                ModifiedFollowing, true, Actual360()));
        }

        auto index = ext::make_shared<Euribor6M>();

        for (Size i = 0; i < 5; ++i) {
            helpers.push_back(ext::make_shared<SwapRateHelper>(
                swapRates[i] / Real(100.0),
                swapTenors[i], calendar,
                Annual, Unadjusted, Thirty360(Thirty360::BondBasis),
                index));
        }

        curve = ext::make_shared<PiecewiseYieldCurve<Discount, LogLinear>>(
            settlement, helpers, Actual360());
        euribor = ext::make_shared<Euribor6M>(Handle<YieldTermStructure>(curve));
    }

    // Compute the par swap rate for a given tenor at settlement
    Real parSwapRate(Period tenor) {
        ext::shared_ptr<VanillaSwap> swap = MakeVanillaSwap(tenor, euribor, 0.0)
            .withSettlementDays(settlementDays)
            .withFixedLegDayCount(Thirty360(Thirty360::BondBasis))
            .withFixedLegTenor(1*Years)
            .withFixedLegCalendar(calendar)
            .withFixedLegConvention(Unadjusted);
        swap->setPricingEngine(ext::make_shared<DiscountingSwapEngine>(
            Handle<YieldTermStructure>(curve)));
        return swap->fairRate();
    }
};

} // anonymous namespace

BOOST_AUTO_TEST_CASE(ParRateSensitivity_5Y) {
    BOOST_TEST_MESSAGE("Testing par rate sensitivity: d(5Y_par)/d(input_rates) via AADC...");

    SavedSettings backup;
    typedef __m256d mmType;
    auto kernel = std::make_shared<AADCFunctions<mmType>>();

    CurveSetup setup;

    // Native baseline
    setup.buildCurve(false);
    double baseline_5y = AAD_PASSIVE(setup.parSwapRate(5*Years));
    BOOST_TEST_MESSAGE("  Native 5Y par rate = " << baseline_5y << "%");

    // Reset for recording
    setup.depositRates.clear();
    setup.swapRates.clear();

    kernel->startRecording();

    setup.buildCurve(true);
    Real par5y = setup.parSwapRate(5*Years);
    auto par5y_res = par5y.markAsOutput();

    kernel->stopRecording();

    kernel->printPassiveExtractLocations(std::cout, "ParRate5Y");
    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    // Forward replay
    KernelRunner runner(kernel, kernel->createWorkSpace());
    for (Size i = 0; i < setup.depositArgs.size(); ++i)
        runner.ws->setVal(setup.depositArgs[i], AAD_PASSIVE(setup.depositRates[i]));
    for (Size i = 0; i < setup.swapArgs.size(); ++i)
        runner.ws->setVal(setup.swapArgs[i], AAD_PASSIVE(setup.swapRates[i]));
    runner.forward();

    double fwd_5y = runner.ws->valp(par5y_res)[0];
    BOOST_TEST_MESSAGE("  Forward 5Y par rate = " << fwd_5y << "%");
    BOOST_CHECK_CLOSE(fwd_5y, baseline_5y, 1e-6);

    // Reverse: d(par5y)/d(each input)
    runner.ws->setDiff(par5y_res, 1.0);
    runner.reverse();

    BOOST_TEST_MESSAGE("  --- AD sensitivities ---");
    std::vector<double> ad_deposit(3), ad_swap(5);
    for (Size i = 0; i < 3; ++i) {
        ad_deposit[i] = runner.ws->diffp(setup.depositArgs[i])[0];
        BOOST_TEST_MESSAGE("  d(par5Y)/d(depo[" << i << "]) = " << ad_deposit[i]);
    }
    for (Size i = 0; i < 5; ++i) {
        ad_swap[i] = runner.ws->diffp(setup.swapArgs[i])[0];
        BOOST_TEST_MESSAGE("  d(par5Y)/d(swap[" << i << "]) = " << ad_swap[i]);
    }

    // FD verification — build fresh curves for each bump
    double h = 1e-5;  // bump in percent
    BOOST_TEST_MESSAGE("  --- FD verification (h=" << h << "%) ---");

    auto fdCompute = [&](std::vector<double> depos, std::vector<double> swaps) -> double {
        Calendar cal = TARGET();
        Date today = cal.adjust(Date(6, April, 2026));
        Settings::instance().evaluationDate() = today;
        Date settl = cal.advance(today, 2, Days);

        Period depositTenors[] = {1*Months, 3*Months, 6*Months};
        Period swapTenors[] = {1*Years, 2*Years, 5*Years, 10*Years, 20*Years};

        std::vector<ext::shared_ptr<RateHelper>> helpers;
        for (Size i = 0; i < 3; ++i)
            helpers.push_back(ext::make_shared<DepositRateHelper>(
                depos[i] / 100.0, depositTenors[i], 2, cal,
                ModifiedFollowing, true, Actual360()));
        auto idx = ext::make_shared<Euribor6M>();
        for (Size i = 0; i < 5; ++i)
            helpers.push_back(ext::make_shared<SwapRateHelper>(
                swaps[i] / 100.0, swapTenors[i], cal,
                Annual, Unadjusted, Thirty360(Thirty360::BondBasis), idx));
        auto crv = ext::make_shared<PiecewiseYieldCurve<Discount, LogLinear>>(
            settl, helpers, Actual360());
        auto euribor = ext::make_shared<Euribor6M>(Handle<YieldTermStructure>(crv));
        ext::shared_ptr<VanillaSwap> swap = MakeVanillaSwap(5*Years, euribor, 0.0)
            .withSettlementDays(2)
            .withFixedLegDayCount(Thirty360(Thirty360::BondBasis))
            .withFixedLegTenor(1*Years)
            .withFixedLegCalendar(cal)
            .withFixedLegConvention(Unadjusted);
        swap->setPricingEngine(ext::make_shared<DiscountingSwapEngine>(
            Handle<YieldTermStructure>(crv)));
        return AAD_PASSIVE(swap->fairRate());
    };

    std::vector<double> baseDepos = {3.50, 3.60, 3.70};
    std::vector<double> baseSwaps = {3.80, 3.90, 4.10, 4.30, 4.50};

    for (Size i = 0; i < 3; ++i) {
        auto d_up = baseDepos; d_up[i] += h;
        auto d_dn = baseDepos; d_dn[i] -= h;
        double fd = (fdCompute(d_up, baseSwaps) - fdCompute(d_dn, baseSwaps)) / (2.0 * h);
        double err = std::abs(fd) > 1e-12
            ? std::abs(ad_deposit[i] - fd) / std::abs(fd) : 0.0;
        BOOST_TEST_MESSAGE("  depo[" << i << "]: AD=" << ad_deposit[i]
                           << " FD=" << fd << " err=" << err * 100 << "%");
        if (std::abs(fd) > 1e-10)
            BOOST_CHECK_SMALL(err, 0.05);  // 5% tolerance
    }

    for (Size i = 0; i < 5; ++i) {
        auto s_up = baseSwaps; s_up[i] += h;
        auto s_dn = baseSwaps; s_dn[i] -= h;
        double fd = (fdCompute(baseDepos, s_up) - fdCompute(baseDepos, s_dn)) / (2.0 * h);
        double err = std::abs(fd) > 1e-12
            ? std::abs(ad_swap[i] - fd) / std::abs(fd) : 0.0;
        BOOST_TEST_MESSAGE("  swap[" << i << "]: AD=" << ad_swap[i]
                           << " FD=" << fd << " err=" << err * 100 << "%");
        if (std::abs(fd) > 1e-10)
            BOOST_CHECK_SMALL(err, 0.05);  // 5% tolerance
    }

    // Structural check: d(5Y_par)/d(5Y_swap_input) should be ~0.01 (=1.0 / 100 from percent scaling)
    BOOST_CHECK_CLOSE(ad_swap[2], 0.01, 1.0);  // within 1%
}

BOOST_AUTO_TEST_CASE(ParRateSensitivity_MultiTenor) {
    BOOST_TEST_MESSAGE("Testing par rate sensitivities for multiple output tenors...");

    SavedSettings backup;
    typedef __m256d mmType;
    auto kernel = std::make_shared<AADCFunctions<mmType>>();

    CurveSetup setup;

    kernel->startRecording();
    setup.buildCurve(true);

    // Compute par rates at 2Y, 5Y, 10Y
    Real par2y = setup.parSwapRate(2*Years);
    Real par5y = setup.parSwapRate(5*Years);
    Real par10y = setup.parSwapRate(10*Years);

    // Sum as single scalar output
    Real total = par2y + par5y + par10y;
    auto total_res = total.markAsOutput();

    kernel->stopRecording();

    kernel->printPassiveExtractLocations(std::cout, "ParRateMultiTenor");
    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    // Forward
    KernelRunner runner(kernel, kernel->createWorkSpace());
    for (Size i = 0; i < setup.depositArgs.size(); ++i)
        runner.ws->setVal(setup.depositArgs[i], AAD_PASSIVE(setup.depositRates[i]));
    for (Size i = 0; i < setup.swapArgs.size(); ++i)
        runner.ws->setVal(setup.swapArgs[i], AAD_PASSIVE(setup.swapRates[i]));
    runner.forward();
    runner.ws->setDiff(total_res, 1.0);
    runner.reverse();

    // Check: each input par rate should influence the output
    // The 5Y swap input should have gradient ~ 1 (direct pin of par5y)
    double d_swap5y = runner.ws->diffp(setup.swapArgs[2])[0];
    double d_swap10y = runner.ws->diffp(setup.swapArgs[3])[0];
    double d_swap2y = runner.ws->diffp(setup.swapArgs[1])[0];

    BOOST_TEST_MESSAGE("  d(total)/d(swap2Y) = " << d_swap2y);
    BOOST_TEST_MESSAGE("  d(total)/d(swap5Y) = " << d_swap5y);
    BOOST_TEST_MESSAGE("  d(total)/d(swap10Y) = " << d_swap10y);

    // Each par rate is roughly unit-sensitive to its own input (scaled by 1/100 from percent)
    BOOST_CHECK_CLOSE(d_swap2y,  0.01, 5.0);  // 2Y input affects par2y
    BOOST_CHECK_CLOSE(d_swap5y,  0.01, 1.0);  // 5Y input affects par5y
    BOOST_CHECK_CLOSE(d_swap10y, 0.01, 1.0);  // 10Y input affects par10y
}

BOOST_AUTO_TEST_SUITE_END()
BOOST_AUTO_TEST_SUITE_END()

#else

BOOST_AUTO_TEST_SUITE(QuantLibTests)
BOOST_AUTO_TEST_SUITE(AADCParRateTests)
BOOST_AUTO_TEST_CASE(NativeMode) {
    BOOST_TEST_MESSAGE("AADC par rate tests skipped (native mode)");
}
BOOST_AUTO_TEST_SUITE_END()
BOOST_AUTO_TEST_SUITE_END()

#endif
