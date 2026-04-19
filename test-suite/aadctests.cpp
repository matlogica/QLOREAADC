#include "toplevelfixture.hpp"
#include "utilities.hpp"

#ifdef AADC_QL

#include "aadc/idouble.h"
#include <ql/AADCTask.hpp>
#include <ql/quotes/aadcquote.hpp>
#include <ql/termstructures/yield/compositezeroyieldstructure.hpp>
#include <ql/termstructures/yield/ratehelpers.hpp>
#include <ql/termstructures/yield/flatforward.hpp>
#include <ql/termstructures/yield/piecewiseyieldcurve.hpp>
#include <ql/termstructures/yield/impliedtermstructure.hpp>
#include <ql/termstructures/yield/forwardspreadedtermstructure.hpp>
#include <ql/termstructures/yield/zerospreadedtermstructure.hpp>
#include <ql/time/calendars/target.hpp>
#include <ql/time/calendars/nullcalendar.hpp>
#include <ql/time/daycounters/actual360.hpp>
#include <ql/time/daycounters/thirty360.hpp>
#include <ql/math/comparison.hpp>
#include <ql/indexes/iborindex.hpp>
#include <ql/currency.hpp>
#include <ql/utilities/dataformatters.hpp>

#include <aadc/aadc.h>

#include <aadc/computeblocks/KernelRunner.hpp>
#include <iomanip>

using namespace QuantLib;
using namespace boost::unit_test_framework;

BOOST_FIXTURE_TEST_SUITE(QuantLibTests, TopLevelFixture)

BOOST_AUTO_TEST_SUITE(AADCQuantLibTests)

struct Datum {
    Integer n;
    TimeUnit units;
    Rate rate;
    aadc::AADCArgument rate_arg;
};

// To run: ./QuantLib/test-suite/quantlib-test-suite --run_test=QuantLibTests/AADC*

inline Real createCurveAndPrice(const std::vector<Real>& mr) {

    BOOST_CHECK(mr.size() == 10);

    SavedSettings backup;
    Calendar calendar;
    Natural settlementDays;
    ext::shared_ptr<YieldTermStructure> termStructure;
    ext::shared_ptr<YieldTermStructure> dummyTermStructure;

    // setup
        calendar = TARGET();
        settlementDays = 2;
        Date today = calendar.adjust(Date::todaysDate());
        Settings::instance().evaluationDate() = today;
        Date settlement = calendar.advance(today,settlementDays,Days);
        Datum depositData[] = {
            { 1, Months, mr[0] },
            { 2, Months, mr[1] },
            { 3, Months, mr[2] },
            { 6, Months, mr[3] },
            { 9, Months, mr[4] }
        };

        for(auto& d : depositData) {
            d.rate_arg = d.rate.markAsInput();
        }

        Datum swapData[] = {
            {  1, Years, mr[5] },
            {  5, Years, mr[6] },
            { 10, Years, mr[7] },
            { 20, Years, mr[8] },
            { 30, Years, mr[9] }
        };

        for(auto& s : swapData) {
            s.rate_arg = s.rate.markAsInput();
        }

        Size deposits = std::size(depositData),
            swaps = std::size(swapData);

        std::vector<ext::shared_ptr<RateHelper> > instruments(deposits+swaps);
        for (Size i=0; i<deposits; i++) {
            instruments[i] = ext::shared_ptr<RateHelper>(new
                    DepositRateHelper(depositData[i].rate/100.0,
                                      depositData[i].n*depositData[i].units,
                                      settlementDays, calendar,
                                      ModifiedFollowing, true,
                                      Actual360()));
        }
        ext::shared_ptr<IborIndex> index(new IborIndex("dummy",
                                                       6*Months,
                                                       settlementDays,
                                                       Currency(),
                                                       calendar,
                                                       ModifiedFollowing,
                                                       false,
                                                       Actual360()));
        for (Size i=0; i<swaps; ++i) {
            instruments[i+deposits] = ext::shared_ptr<RateHelper>(new
                    SwapRateHelper(swapData[i].rate/100.0,
                                   swapData[i].n*swapData[i].units,
                                   calendar,
                                   Annual, Unadjusted, Thirty360(Thirty360::BondBasis),
                                   index));
        }
        termStructure = ext::shared_ptr<YieldTermStructure>(new
                PiecewiseYieldCurve<Discount,LogLinear>(settlement,
                                                        instruments, Actual360()));
        dummyTermStructure = ext::shared_ptr<YieldTermStructure>(new
                PiecewiseYieldCurve<Discount,LogLinear>(settlement,
                                                        instruments, Actual360()));


    Real df_sum = 0;

    Date d = calendar.adjust(Date::todaysDate());

    for (int i = 10; i < 3000; ++i) {
        Real df = termStructure->discount(d + i);
        df_sum += df;
    }

    return df_sum;
}

BOOST_AUTO_TEST_CASE(BootstrapLogLinear) {

using namespace aadc;

typedef __m256d mmType;

    std::shared_ptr<AADCFunctions<mmType> > kernel = std::make_shared<AADCFunctions<mmType> >();


    std::vector<Real> market_rates = {4.581, 4.573, 4.557, 4.496, 4.490, 4.54, 4.99, 5.47, 5.89, 5.96};


    auto ql_df_sum = createCurveAndPrice(market_rates);

    kernel->startRecording();

    std::vector<AADCArgument> mr_args;
    for (const auto& mr : market_rates) {
        mr_args.push_back(mr.markAsInput());
    }

    auto rec_df_sum = createCurveAndPrice(market_rates);

    AADCResult df_sum_res = rec_df_sum.markAsOutput();

    kernel->stopRecording();

    kernel->printPassiveExtractLocations(std::cout, "BootstrapLogLinear");

    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    KernelRunner runner(kernel, kernel->createWorkSpace());

    for (int i = 0; i < market_rates.size(); ++i) {
        runner.ws->setVal(mr_args[i], market_rates[i].val);
    }

    runner.forward();

    Real aadc_df_sum = runner.ws->valp(df_sum_res)[0];

    std::cout << std::setprecision(15);
    std::cout << "AADC df_sum: " << aadc_df_sum << " QuantLib df_sum: " << ql_df_sum << " diff: " << std::fabs(aadc_df_sum - ql_df_sum) << std::endl;

    BOOST_CHECK_MESSAGE(std::fabs(aadc_df_sum - ql_df_sum) < 1e-10, "AADC df_sum: " << aadc_df_sum << " QuantLib df_sum: " << ql_df_sum << " diff: " << std::fabs(aadc_df_sum - ql_df_sum));

    runner.ws->setDiff(df_sum_res, 1.0);

    runner.reverse();

    for (int i = 0; i < market_rates.size(); ++i) {
        std::cout << "mr[" << i << "] = " << runner.ws->diffp(mr_args[i])[0] << " ";
        double save_val = market_rates[i].val;
        double h = 1e-6;
        market_rates[i].val += h;
        auto df_sum_up = createCurveAndPrice(market_rates);
        market_rates[i].val = save_val;
        market_rates[i].val -= h;
        auto df_sum_down = createCurveAndPrice(market_rates);
        market_rates[i].val = save_val;
        double fd = ((df_sum_up - df_sum_down) / (2 * h)).val;
        std::cout << "fd[" << i << "] = " << fd << std::endl;

        BOOST_CHECK_MESSAGE(std::fabs(fd - runner.ws->diffp(mr_args[i])[0]) < 1e-4, "fd[" << i << "] = " << fd << " AADC: " << runner.ws->diffp(mr_args[i])[0]);
    }
}

BOOST_AUTO_TEST_CASE(QLRequireMacroWithIBool) {
    // Test that QL_REQUIRE works correctly with ibool conditions
    // during both normal execution and AADC recording.
    // QL_REQUIRE uses AADC_QL_REQUIRE_HELPER to convert ibool->bool
    // without triggering passive conversion warnings.

    using namespace aadc;
    typedef __m256d mmType;

    Real x = 1.0;
    Real y = 2.0;

    // 1. Test QL_REQUIRE with ibool conditions outside recording
    BOOST_CHECK_NO_THROW(QL_REQUIRE(x > 0.0, "x should be positive"));
    BOOST_CHECK_NO_THROW(QL_REQUIRE(x != y, "x should differ from y"));
    BOOST_CHECK_NO_THROW(QL_REQUIRE(x < y, "x should be less than y"));
    BOOST_CHECK_THROW(QL_REQUIRE(x > y, "expected failure"), QuantLib::Error);

    // 2. Test QL_REQUIRE during AADC recording -- must not trigger passive warnings
    std::shared_ptr<AADCFunctions<mmType>> kernel = std::make_shared<AADCFunctions<mmType>>();

    kernel->startRecording();

    Real a = 5.0;
    auto a_arg = a.markAsInput();

    // These QL_REQUIRE calls happen during recording.
    // Before the fix, each ibool comparison would trigger a passive warning.
    BOOST_CHECK_NO_THROW(QL_REQUIRE(a > 0.0, "a should be positive"));
    BOOST_CHECK_NO_THROW(QL_REQUIRE(a != 0.0, "a should be non-zero"));
    BOOST_CHECK_NO_THROW(QL_REQUIRE(a < 100.0, "a should be < 100"));

    // Null<Real> comparisons -- these use the operator overloads
    BOOST_CHECK_NO_THROW(QL_REQUIRE(a != Null<Real>(), "a should not be null"));
    Real null_val = Null<Real>();
    BOOST_CHECK_NO_THROW(QL_REQUIRE(null_val == Null<Real>(), "null should be null"));

    // QL_ENSURE too
    BOOST_CHECK_NO_THROW(QL_ENSURE(a > 0.0, "a should be positive"));

    Real result = a * 2.0;
    auto res = result.markAsOutput();

    kernel->stopRecording();

    // Verify zero passive warnings during recording
    kernel->printPassiveExtractLocations(std::cout, "QLRequireMacroWithIBool");
    BOOST_CHECK_MESSAGE(kernel->getPassiveWarnings().empty(),
        "QL_REQUIRE should not trigger passive warnings during recording");

    // 3. Test that kernel forward execution works
    KernelRunner runner(kernel, kernel->createWorkSpace());
    runner.ws->setVal(a_arg, 5.0);
    runner.forward();

    double fwd_result = runner.ws->valp(res)[0];
    BOOST_CHECK_CLOSE(fwd_result, 10.0, 1e-10);

    // 4. Test reverse -- sensitivity of 2*a w.r.t. a should be 2
    runner.ws->setDiff(res, 1.0);
    runner.reverse();
    double adj = runner.ws->diffp(a_arg)[0];
    BOOST_CHECK_CLOSE(adj, 2.0, 1e-10);
}

BOOST_AUTO_TEST_CASE(AADCTaskRegistryBasics) {
    // Test AADCKernelInputOutputRegistry initialization, registration, dedup, and reset.

    using namespace aadc;

    auto& registry = AADCKernelInputOutputRegistryInstance();
    registry.reset();

    // After reset, everything should be empty
    BOOST_CHECK(registry.inputs.empty());
    BOOST_CHECK(registry.input_values.empty());
    BOOST_CHECK(registry.input_times.empty());
    BOOST_CHECK(registry.input_types.empty());
    BOOST_CHECK(registry.input_idoubles.empty());
    BOOST_CHECK(registry.input_index.empty());
    BOOST_CHECK(registry.input_index_str.empty());
    BOOST_CHECK(registry.outputs.empty());
    BOOST_CHECK_EQUAL(static_cast<int>(registry.task), static_cast<int>(AADCTaskNone));
    BOOST_CHECK(!registry.markIRQuotes);

    // Set task
    registry.task = AADCTaskIncrementalPricing;
    BOOST_CHECK_EQUAL(static_cast<int>(registry.task), static_cast<int>(AADCTaskIncrementalPricing));

    // Register a market input (outside recording -- just tests the data structures)
    registry.input_idoubles.push_back(idouble(0.99));
    registry.input_index_str["EUR-OIS/42000"] = 0;
    registry.inputs.push_back({"EUR-OIS/42000", AADCArgument()});
    registry.input_values.push_back(0.99);
    registry.input_times.push_back(1.5);
    registry.input_types.push_back(AADCInputDiscountFactor);

    BOOST_CHECK_EQUAL(registry.input_idoubles.size(), 1u);
    BOOST_CHECK_EQUAL(registry.input_index_str.size(), 1u);
    BOOST_CHECK_EQUAL(registry.input_types[0], AADCInputDiscountFactor);

    // Dedup: same key should find existing
    auto it = registry.input_index_str.find("EUR-OIS/42000");
    BOOST_CHECK(it != registry.input_index_str.end());
    BOOST_CHECK_EQUAL(it->second, 0u);

    // Different key should not be found
    it = registry.input_index_str.find("USD-OIS/42000");
    BOOST_CHECK(it == registry.input_index_str.end());

    // Reset clears everything
    registry.reset();
    BOOST_CHECK(registry.inputs.empty());
    BOOST_CHECK(registry.input_idoubles.empty());
    BOOST_CHECK(registry.input_index_str.empty());
}

BOOST_AUTO_TEST_CASE(AADCTaskRegistryDuringRecording) {
    // Test aadcRegisterMarketInput during actual AADC recording.
    // Verifies dedup and that registered inputs produce correct kernel values.

    using namespace aadc;
    typedef __m256d mmType;

    auto& registry = AADCKernelInputOutputRegistryInstance();
    registry.reset();
    registry.task = AADCTaskIncrementalPricing;

    std::shared_ptr<AADCFunctions<mmType>> kernel = std::make_shared<AADCFunctions<mmType>>();
    registry.aadc_kernel = kernel;

    kernel->startRecording();

    // Register two different DFs
    idouble df1 = 0.995;
    idouble df2 = 0.980;
    idouble df1_registered = aadcRegisterMarketInput(df1, "EUR-OIS/1Y", AADCInputDiscountFactor, 1.0);
    idouble df2_registered = aadcRegisterMarketInput(df2, "EUR-OIS/5Y", AADCInputDiscountFactor, 5.0);

    BOOST_CHECK_EQUAL(registry.inputs.size(), 2u);
    BOOST_CHECK_EQUAL(registry.input_types[0], AADCInputDiscountFactor);
    BOOST_CHECK_EQUAL(registry.input_types[1], AADCInputDiscountFactor);
    BOOST_CHECK_CLOSE(registry.input_times[0], 1.0, 1e-10);
    BOOST_CHECK_CLOSE(registry.input_times[1], 5.0, 1e-10);

    // Dedup: re-register same key should return existing idouble, no new entry
    idouble df1_again = aadcRegisterMarketInput(df1, "EUR-OIS/1Y", AADCInputDiscountFactor, 1.0);
    BOOST_CHECK_EQUAL(registry.inputs.size(), 2u);  // still 2, not 3

    // Register a quote-type input (FX)
    idouble fx = 1.0850;
    idouble fx_registered = aadcRegisterMarketInput(fx, "FX/EURUSD", AADCInputQuote, 0.0);
    BOOST_CHECK_EQUAL(registry.inputs.size(), 3u);
    BOOST_CHECK_EQUAL(registry.input_types[2], AADCInputQuote);

    // Build a simple computation: portfolio value = df1 * 100 + df2 * 200 + fx * 50
    Real npv = df1_registered * 100.0 + df2_registered * 200.0 + fx_registered * 50.0;
    auto npv_res = npv.markAsOutput();

    kernel->stopRecording();

    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    // Forward pass
    KernelRunner runner(kernel, kernel->createWorkSpace());
    runner.ws->setVal(registry.inputs[0].second, 0.995);  // df1
    runner.ws->setVal(registry.inputs[1].second, 0.980);  // df2
    runner.ws->setVal(registry.inputs[2].second, 1.085);  // fx

    runner.forward();

    double fwd_npv = runner.ws->valp(npv_res)[0];
    double expected_npv = 0.995 * 100.0 + 0.980 * 200.0 + 1.085 * 50.0;
    BOOST_CHECK_CLOSE(fwd_npv, expected_npv, 1e-10);

    // Reverse pass -- check sensitivities
    runner.ws->setDiff(npv_res, 1.0);
    runner.reverse();

    BOOST_CHECK_CLOSE(runner.ws->diffp(registry.inputs[0].second)[0], 100.0, 1e-10);  // d(npv)/d(df1)
    BOOST_CHECK_CLOSE(runner.ws->diffp(registry.inputs[1].second)[0], 200.0, 1e-10);  // d(npv)/d(df2)
    BOOST_CHECK_CLOSE(runner.ws->diffp(registry.inputs[2].second)[0], 50.0, 1e-10);   // d(npv)/d(fx)

    registry.reset();
}

BOOST_AUTO_TEST_CASE(YieldCurveDFMarking) {
    // Test that YieldTermStructure::discount(Date) registers DFs as AADC inputs
    // when task is AADCTaskIncrementalPricing and curveId is set.

    SavedSettings backup;
    using namespace aadc;
    typedef __m256d mmType;

    auto& registry = AADCKernelInputOutputRegistryInstance();
    registry.reset();
    registry.task = AADCTaskIncrementalPricing;

    std::shared_ptr<AADCFunctions<mmType>> kernel = std::make_shared<AADCFunctions<mmType>>();
    registry.aadc_kernel = kernel;

    Calendar cal = TARGET();
    Date today = cal.adjust(Date::todaysDate());
    Settings::instance().evaluationDate() = today;
    Date settlement = cal.advance(today, 2, Days);

    // Build a flat forward curve with curveId
    auto curve = ext::make_shared<FlatForward>(settlement, 0.03, Actual360());
    curve->setCurveId("TEST-CURVE");

    kernel->startRecording();

    // Get DFs -- these should be registered as inputs
    Date d1 = cal.advance(today, 1, Years);
    Date d2 = cal.advance(today, 5, Years);
    Real df1 = curve->discount(d1);
    Real df2 = curve->discount(d2);

    // Same date again -- should dedup
    Real df1_again = curve->discount(d1);

    // Compute something
    Real result = df1 * 100.0 + df2 * 200.0;
    auto res = result.markAsOutput();

    kernel->stopRecording();

    // Check registrations
    BOOST_CHECK_EQUAL(registry.inputs.size(), 2u);  // 2 dates, not 3 (dedup)
    BOOST_CHECK(registry.inputs[0].first.find("TEST-CURVE") != std::string::npos);
    BOOST_CHECK_EQUAL(registry.input_types[0], AADCInputDiscountFactor);
    BOOST_CHECK_EQUAL(registry.input_types[1], AADCInputDiscountFactor);
    BOOST_CHECK(registry.input_times[0] > 0.0);  // time > 0 for 1Y
    BOOST_CHECK(registry.input_times[1] > registry.input_times[0]);  // 5Y > 1Y

    // Forward + reverse
    KernelRunner runner(kernel, kernel->createWorkSpace());
    runner.ws->setVal(registry.inputs[0].second, AAD_PASSIVE(df1));
    runner.ws->setVal(registry.inputs[1].second, AAD_PASSIVE(df2));
    runner.forward();

    double fwd = runner.ws->valp(res)[0];
    BOOST_CHECK_CLOSE(fwd, AAD_PASSIVE(df1) * 100.0 + AAD_PASSIVE(df2) * 200.0, 1e-10);

    runner.ws->setDiff(res, 1.0);
    runner.reverse();
    BOOST_CHECK_CLOSE(runner.ws->diffp(registry.inputs[0].second)[0], 100.0, 1e-10);
    BOOST_CHECK_CLOSE(runner.ws->diffp(registry.inputs[1].second)[0], 200.0, 1e-10);

    // Verify no passive warnings
    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    registry.reset();
}

BOOST_AUTO_TEST_CASE(AADCQuoteTest) {
    // Test AADCQuote wrapping -- marks value as input on first access during recording.

    using namespace aadc;
    typedef __m256d mmType;

    auto& registry = AADCKernelInputOutputRegistryInstance();
    registry.reset();
    registry.task = AADCTaskIncrementalPricing;

    std::shared_ptr<AADCFunctions<mmType>> kernel = std::make_shared<AADCFunctions<mmType>>();
    registry.aadc_kernel = kernel;

    // Create underlying quote and wrap in AADCQuote
    auto underlying = ext::make_shared<SimpleQuote>(1.0850);
    Handle<Quote> handle(underlying);
    auto aadcQuote = ext::make_shared<AADCQuote>(handle, "FX/EURUSD");

    // Outside recording -- should just return value
    Real val_before = aadcQuote->value();
    BOOST_CHECK_CLOSE(AAD_PASSIVE(val_before), 1.0850, 1e-10);
    BOOST_CHECK(registry.inputs.empty());  // nothing registered yet

    kernel->startRecording();

    // During recording -- first access should register as input
    Real val = aadcQuote->value();
    BOOST_CHECK_EQUAL(registry.inputs.size(), 1u);
    BOOST_CHECK_EQUAL(registry.input_types[0], AADCInputQuote);
    BOOST_CHECK(registry.inputs[0].first.find("FX/EURUSD") != std::string::npos);

    // Second access -- should dedup (still 1 input)
    Real val2 = aadcQuote->value();
    BOOST_CHECK_EQUAL(registry.inputs.size(), 1u);

    // Use in computation
    Real result = val * 1000.0;
    auto res = result.markAsOutput();

    kernel->stopRecording();

    BOOST_CHECK(kernel->getPassiveWarnings().empty());

    // Forward + reverse
    KernelRunner runner(kernel, kernel->createWorkSpace());
    runner.ws->setVal(registry.inputs[0].second, 1.0850);
    runner.forward();
    BOOST_CHECK_CLOSE(runner.ws->valp(res)[0], 1085.0, 1e-10);

    runner.ws->setDiff(res, 1.0);
    runner.reverse();
    BOOST_CHECK_CLOSE(runner.ws->diffp(registry.inputs[0].second)[0], 1000.0, 1e-10);

    registry.reset();
}

BOOST_AUTO_TEST_CASE(CostFunctionInvalidateCaches) {
    // Test that CostFunction has invalidateCaches() virtual method

    class TestCostFunction : public CostFunction {
    public:
        mutable bool cacheValid = true;
        Real value(const Array& x) const override { return x[0]; }
        Array values(const Array& x) const override { return x; }
        void invalidateCaches() const override { cacheValid = false; }
    };

    TestCostFunction cf;
    BOOST_CHECK(cf.cacheValid);
    cf.invalidateCaches();
    BOOST_CHECK(!cf.cacheValid);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // AADC_QL
