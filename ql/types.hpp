/* -*- mode: c++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */

/*
 Copyright (C) 2000, 2001, 2002, 2003 RiskMap srl
 Copyright (C) 2003, 2004, 2005 StatPro Italia srl

 This file is part of QuantLib, a free-software/open-source library
 for financial quantitative analysts and developers - http://quantlib.org/

 QuantLib is free software: you can redistribute it and/or modify it
 under the terms of the QuantLib license.  You should have received a
 copy of the license along with this program; if not, please email
 <quantlib-dev@lists.sf.net>. The license is also available online at
 <https://www.quantlib.org/license.shtml>.

 This program is distributed in the hope that it will be useful, but WITHOUT
 ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 FOR A PARTICULAR PURPOSE.  See the license for more details.
*/

/*! \file types.hpp
    \brief Custom types
*/

#ifndef quantlib_types_hpp
#define quantlib_types_hpp

#include <cstdint>

#define AADCBOOST_CHECK_SMALL(x,y) {x; y;}
#define AADCBOOST_CHECK_CLOSE(x,y,tol) {x;y;tol;}

#define AADCBOOST_TEST1(x) {x; }
#define AADCBOOST_TEST2(x, msg) { x; }


// NG PORT. Boost 1.89+: serialization/throw_exception.hpp uses
// boost::throw_exception without including its own header. Force-include early.
#include <boost/throw_exception.hpp>

#ifdef AADC_QL
// ─── NG PORT ────────────────────────────────────────────────────────────────
// The AADC 1.x SDK headers (<aadc/idouble.h>, <aadc/ibool.h>, ...) no longer
// exist. Everything they provided is assembled here on top of the aadc-ng
// umbrella header. The 1.x-shaped <aadc/*.h> includes elsewhere in QL/ORE are
// satisfied by forwarder stubs (aadcng-compat/aadc/) that just re-enter this
// file, so no other translation unit needed editing for the header swap.

#include <sstream>

// Override the assert hook BEFORE <aadcNG/aadcNG.h> is pulled in — errorsNG.h
// defines AADCNG_USER_ASSERT only `#ifndef`. This makes AADC_ASSERT throw a
// QuantLib::Error rather than std::runtime_error, which is what QL tests catch.
// (ql/errors.hpp includes this file, so the helper is forward-declared.)
namespace QuantLib {
    class Error;
    void AADC_QL_throw_error(const char* file, long line, const std::string& msg);
}
#define AADCNG_USER_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::ostringstream _aadc_ql_msg; \
            _aadc_ql_msg << msg; \
            ::QuantLib::AADC_QL_throw_error(__FILE__, __LINE__, _aadc_ql_msg.str()); \
        } \
    } while(0)
#define AADC_USER_ASSERT(cond, msg) AADCNG_USER_ASSERT(cond, msg)

#include <aadcNG/aadcNG.h>

// aadc-ng spells its assert AADCNG_ASSERT; 1.x call sites say AADC_ASSERT.
#ifndef AADC_ASSERT
#define AADC_ASSERT(cond, msg) AADCNG_ASSERT(cond, msg)
#endif

// 1.x names aliased onto the NG types so QL/ORE sources that spell `idouble`,
// `ibool`, `iint`, `std::complex<idouble>` compile unedited.
typedef idoubleNG idouble;
typedef iboolNG   ibool;
typedef iintNG    iint;

// aadc-ng keeps idoubleNG math strictly in namespace std (no global re-exports,
// by design — see idoubleNG.h). QL/ORE call these UNQUALIFIED from namespace
// QuantLib, and idoubleNG is a global-scope type, so ADL never reaches std.
// Re-export here (QL-port scope only) to keep unqualified `log(Real)` etc.
// resolving exactly as they did with Real=double.
using std::exp;   using std::log;   using std::sqrt;  using std::pow;
using std::expm1; using std::log1p; using std::log10; using std::log2;
using std::sin;   using std::cos;   using std::tan;
using std::asin;  using std::acos;  using std::atan;  using std::atan2;
using std::sinh;  using std::cosh;  using std::tanh;
using std::asinh; using std::acosh; using std::atanh;
using std::erf;   using std::erfc;  using std::cbrt;
// NOT std::hypot: svd.cpp carries its own AD-aware anonymous-namespace hypot
// (NG's std::hypot(idoubleNG) is a passive fallback) and re-exporting here
// makes every unqualified call there ambiguous.
using std::fabs;  using std::floor; using std::ceil;  using std::round;
using std::trunc; using std::fmod;  using std::copysign;
using std::fmin;  using std::fmax;

// Boost 1.89+ requires an explicit hash_value for non-arithmetic types. Must be
// declared BEFORE any Boost header that reaches boost::hash.
#ifndef AADC_BOOST_HASH_DEFINED
#define AADC_BOOST_HASH_DEFINED
#include <functional>
#include <boost/container_hash/hash_fwd.hpp>
namespace boost {
    inline std::size_t hash_value(const idoubleNG& x) {
        return std::hash<double>{}(x.val);
    }
    template<> struct hash<idoubleNG> {
        std::size_t operator()(const idoubleNG& x) const {
            return std::hash<double>{}(x.val);
        }
    };
}
#endif

#include <numeric>

typedef idoubleNG Real;   // define it globally
typedef iboolNG   QLBool; // define it globally

// 1.x compat: CAAD_iBoolVarIsRandom(const bool*) took the address of the
// iboolNG payload. NG exposes the same question as iboolNG::isRandom(); the
// pointer form has no NG counterpart, and its single QL call site
// (AADC_QL_REQUIRE_HELPER below) has been rewritten to use isRandom().
inline bool CAAD_iBoolVarIsRandom(const bool* /*p*/) noexcept { return false; }

// 1.x `AAD_PASSIVE(x)` was pass-through for non-idouble types, and the 1.x
// conversion script wrapped string literals / enum values / pointers in it.
// NG's `extractPassiveValue` contract only covers idoubleNG/iboolNG plus an
// is_arithmetic template, so add the fallbacks those call sites need.
namespace aadcNG { namespace ng_port_aad_passive_fallback {
    inline const char* extractPassiveValue(const char* s, const char*, uint64_t, uint64_t) noexcept { return s; }
    inline char*       extractPassiveValue(char* s,       const char*, uint64_t, uint64_t) noexcept { return s; }
}}
namespace aadcNG {
    using ng_port_aad_passive_fallback::extractPassiveValue;
    // Pointer passthrough — matches the AAD_PASSIVE_PTR(p) shape.
    template<class T>
    inline T* extractPassiveValue(T* p, const char*, uint64_t, uint64_t) noexcept { return p; }
}
// 1.x had a distinct pointer macro; NG folds it into AAD_PASSIVE via the
// overload above.
#ifndef AAD_PASSIVE_PTR
#define AAD_PASSIVE_PTR(x) AAD_PASSIVE(x)
#endif

#include <random>
namespace aadcstd {
  // 1.x <aadc/aadc_random.h> re-exported the std distributions (QL's
  // catrisk.hpp and friends spell them `aadcstd::`).
  using ::std::exponential_distribution;
  using ::std::gamma_distribution;
  using ::std::normal_distribution;
  using ::std::uniform_real_distribution;
  using ::std::uniform_int_distribution;
  using ::std::bernoulli_distribution;
  using ::std::poisson_distribution;
  using ::std::binomial_distribution;
  using ::std::lognormal_distribution;
  using ::std::cauchy_distribution;
  using ::std::chi_squared_distribution;
  using ::std::student_t_distribution;
  using ::std::weibull_distribution;
  using ::std::discrete_distribution;
  using ::std::piecewise_constant_distribution;
  using ::std::piecewise_linear_distribution;
  using ::std::mt19937;
  using ::std::mt19937_64;
}

namespace aadcstd {
  template<typename _InputIterator1, typename _InputIterator2>
    inline Real
    inner_product(_InputIterator1 __first1, _InputIterator1 __last1,
                  _InputIterator2 __first2, double __init)
    {
      return std ::inner_product(__first1, __last1, __first2, Real(__init));
    }
  template<typename _InputIterator1, typename _InputIterator2, typename T>
    inline T
    inner_product(_InputIterator1 __first1, _InputIterator1 __last1,
                  _InputIterator2 __first2, T __init)
    {
      return std ::inner_product(__first1, __last1, __first2, __init);
    }


  template<typename _InputIterator>
    inline Real
    accumulate(_InputIterator __first, _InputIterator __last, double __init)
    {
      return std::accumulate(__first, __last, Real(__init));
    }
  template<typename _InputIterator>
    inline Real
    accumulate(_InputIterator __first, _InputIterator __last, Real __init)
    {
      return std::accumulate(__first, __last, __init);
    }
  template<typename _InputIterator, class Op>
    inline Real
    accumulate(_InputIterator __first, _InputIterator __last, double __init, Op op)
    {
      return std::accumulate(__first, __last, Real(__init), op);
    }
  template<typename _InputIterator, class Op>
    inline Real
    accumulate(_InputIterator __first, _InputIterator __last, Real __init, Op op)
    {
      return std::accumulate(__first, __last, __init, op);
    }
}

#else
// NG PORT: 1.x's <aadc/aadc_passive.h> supplied the no-op AAD_* macros for the
// non-AADC build. They are defined inline at the bottom of this file instead.
typedef double Real;
#endif

#include <ql/qldefines.hpp>
#include <cstddef>

namespace QuantLib {

    //! integer number
    /*! \ingroup types */
    typedef QL_INTEGER Integer;

    //! large integer number
    /*! \ingroup types */
    typedef QL_BIG_INTEGER BigInteger;

    //! positive integer
    /*! \ingroup types */
    typedef unsigned QL_INTEGER Natural;

    //! large positive integer
    typedef unsigned QL_BIG_INTEGER BigNatural;

    //! real number
    /*! \ingroup types */
#ifdef AADC_QL
    typedef idouble Real;
#else
    typedef double Real;
#endif

typedef double pReal; // passive Real

#ifdef AADC_QL
    typedef ibool QLBool;
#else
    typedef bool QLBool;
#endif

    //! decimal number
    /*! \ingroup types */
    typedef Real Decimal;

    //! size of a container
    /*! \ingroup types */
    typedef uint64_t Size;

    //! continuous quantity with 1-year units
    /*! \ingroup types */
    typedef Real Time;

    //! discount factor between dates
    /*! \ingroup types */
    typedef Real DiscountFactor;

    //! interest rates
    /*! \ingroup types */
    typedef Real Rate;

    //! spreads on interest rates
    /*! \ingroup types */
    typedef Real Spread;

    //! volatility
    /*! \ingroup types */
    typedef Real Volatility;

    //! probability
    /*! \ingroup types */
    typedef Real Probability;

}
#ifdef AADC_QL
    // ─── NG PORT ────────────────────────────────────────────────────────────
    // Replaces 1.x's <aadc/aadc_boost.h> + <aadc/aadc_random.h> bundles.
    namespace aadcboost = boost;

    // used during AADC conversion script
    inline idoubleNG Real_Disambiguate(const idoubleNG& x) { return x; }
    inline idoubleNG Real_Disambiguate(const double& x)    { return x; }

    // boost::numeric::ublas::promote_traits rows for the active types.
    #include <boost/numeric/ublas/traits.hpp>
    namespace boost { namespace numeric { namespace ublas {
        template<class X, class Y> struct promote_traits;
        template<> struct promote_traits<idoubleNG, idoubleNG> { typedef idoubleNG promote_type; };
        template<> struct promote_traits<idoubleNG, double>    { typedef idoubleNG promote_type; };
        template<> struct promote_traits<double, idoubleNG>    { typedef idoubleNG promote_type; };
        // aadc-ng issue #249 made the arithmetic operators return `idoubleNGG`
        // (a materialised value + tape index — NOT a reference-capturing
        // expression-template node). A ublas expression built out of operator
        // results is therefore typed on idoubleNGG and needs its own rows, all
        // collapsing to idoubleNG, the storage type.
        template<> struct promote_traits<idoubleNGG, idoubleNGG> { typedef idoubleNG promote_type; };
        template<> struct promote_traits<idoubleNGG, idoubleNG>  { typedef idoubleNG promote_type; };
        template<> struct promote_traits<idoubleNG, idoubleNGG>  { typedef idoubleNG promote_type; };
        template<> struct promote_traits<idoubleNGG, double>     { typedef idoubleNG promote_type; };
        template<> struct promote_traits<double, idoubleNGG>     { typedef idoubleNG promote_type; };
    }}}

    // std::fpclassify / std::signbit for idoubleNG — boost internals reach
    // them by QUALIFIED lookup (`::std::fpclassify(t)`), so these must be
    // declared before any boost header that pulls fpclassify.hpp.
    namespace std {
        inline int  fpclassify(const idoubleNG& x) noexcept { return ::std::fpclassify(x.val); }
        inline bool signbit   (const idoubleNG& x) noexcept { return ::std::signbit  (x.val); }
    }

    namespace boost { namespace math {
        inline bool isfinite  (const idoubleNG& x) noexcept { return std::isfinite (x.val); }
        inline bool isnan     (const idoubleNG& x) noexcept { return std::isnan    (x.val); }
        inline bool isinf     (const idoubleNG& x) noexcept { return std::isinf    (x.val); }
        inline bool isnormal  (const idoubleNG& x) noexcept { return std::isnormal (x.val); }
        inline int  fpclassify(const idoubleNG& x) noexcept { return std::fpclassify(x.val); }
        inline bool signbit   (const idoubleNG& x) noexcept { return std::signbit  (x.val); }
    }}

    // boost interop rows: is_arithmetic / is_floating_point, hash_value,
    // promote_args_2 (+ promote_args_permissive on Boost >= 1.87),
    // policies::evaluation, the accumulators result_of_* clamps, and the
    // boost.test comp_supertype forward declaration.
    //
    // These are NOT hand-rolled here. aadc-ng issue #249 made the arithmetic
    // and unary-math operators return `idoubleNGG`, so every one of those rows
    // needs an idoubleNGG twin — and the G rows CANNOT be an enumerated partner
    // list, because boost instantiates promote_args_2 with whatever it happens
    // to carry, POLICY types included (tcopulapolicy -> students_t -> tgamma).
    // They have to be PARTIAL specialisations over an unconstrained partner
    // plus a full specialisation per same-type/cross-G pair to break the
    // ambiguity. aadc-ng ships exactly that, with per-section opt-out macros.
    #include <aadcNG/boost.h>

    // Global ldexp — boost internals call it unqualified as `ldexp(T, int)`.
    inline idoubleNG ldexp(const idoubleNG& x, int n) noexcept {
        return idoubleNG(x * std::ldexp(1.0, n));
    }

    // boost::math special-function shims. The gamma family has no AD catalog
    // entry, so it routes through the passive value; erf/erfc DO (see
    // idoubleNG.h's AADCNG_STD_UNARY(erf,...)) and stay on the tape.
    #include <boost/math/special_functions/gamma.hpp>
    #include <boost/math/special_functions/erf.hpp>

    namespace aadcng_boost_math_detail {
        template<typename T> inline double tgamma_p     (T x) { using namespace boost::math; return tgamma<double>(static_cast<double>(x)); }
        template<typename T> inline double lgamma_p     (T x) { using namespace boost::math; return lgamma<double>(static_cast<double>(x)); }
        template<typename T> inline double tgamma1pm1_p (T x) { using namespace boost::math; return tgamma1pm1<double>(static_cast<double>(x)); }
        template<typename A, typename X> inline double gamma_p_p    (A a, X x) { using namespace boost::math; return gamma_p<double>(static_cast<double>(a), static_cast<double>(x)); }
        template<typename A, typename X> inline double gamma_q_p    (A a, X x) { using namespace boost::math; return gamma_q<double>(static_cast<double>(a), static_cast<double>(x)); }
        template<typename A, typename P> inline double gamma_p_inv_p(A a, P p) { using namespace boost::math; return gamma_p_inv<double>(static_cast<double>(a), static_cast<double>(p)); }
        template<typename A, typename P> inline double gamma_q_inv_p(A a, P p) { using namespace boost::math; return gamma_q_inv<double>(static_cast<double>(a), static_cast<double>(p)); }
    }

    namespace boost { namespace math {
        inline idoubleNG erf (const idoubleNG& x) noexcept { return idoubleNG(std::erf (x)); }
        inline idoubleNG erfc(const idoubleNG& x) noexcept { return idoubleNG(std::erfc(x)); }
        template<typename Policy>
        inline idoubleNG erf (const idoubleNG& x, const Policy&) noexcept { return boost::math::erf (x); }
        template<typename Policy>
        inline idoubleNG erfc(const idoubleNG& x, const Policy&) noexcept { return boost::math::erfc(x); }

        inline idoubleNG erf_inv (const idoubleNG& x) noexcept { return idoubleNG(boost::math::erf_inv <double>(x.val)); }
        inline idoubleNG erfc_inv(const idoubleNG& x) noexcept { return idoubleNG(boost::math::erfc_inv<double>(x.val)); }
        template<typename Policy>
        inline idoubleNG erf_inv (const idoubleNG& x, const Policy& pol) noexcept { return idoubleNG(boost::math::erf_inv <double>(x.val, pol)); }
        template<typename Policy>
        inline idoubleNG erfc_inv(const idoubleNG& x, const Policy& pol) noexcept { return idoubleNG(boost::math::erfc_inv<double>(x.val, pol)); }

        inline idoubleNG tgamma     (const idoubleNG& x) noexcept { return idoubleNG(::aadcng_boost_math_detail::tgamma_p    (x.val)); }
        inline idoubleNG lgamma     (const idoubleNG& x) noexcept { return idoubleNG(::aadcng_boost_math_detail::lgamma_p    (x.val)); }
        inline idoubleNG tgamma1pm1 (const idoubleNG& x) noexcept { return idoubleNG(::aadcng_boost_math_detail::tgamma1pm1_p(x.val)); }
        inline idoubleNG gamma_p    (const idoubleNG& a, const idoubleNG& x) noexcept { return idoubleNG(::aadcng_boost_math_detail::gamma_p_p    (a.val, x.val)); }
        inline idoubleNG gamma_q    (const idoubleNG& a, const idoubleNG& x) noexcept { return idoubleNG(::aadcng_boost_math_detail::gamma_q_p    (a.val, x.val)); }
        inline idoubleNG gamma_p_inv(const idoubleNG& a, const idoubleNG& p) noexcept { return idoubleNG(::aadcng_boost_math_detail::gamma_p_inv_p(a.val, p.val)); }
        inline idoubleNG gamma_q_inv(const idoubleNG& a, const idoubleNG& p) noexcept { return idoubleNG(::aadcng_boost_math_detail::gamma_q_inv_p(a.val, p.val)); }
        template<typename Policy> inline idoubleNG tgamma     (const idoubleNG& x, const Policy&) noexcept { return boost::math::tgamma    (x); }
        template<typename Policy> inline idoubleNG lgamma     (const idoubleNG& x, const Policy&) noexcept { return boost::math::lgamma    (x); }
        template<typename Policy> inline idoubleNG tgamma1pm1 (const idoubleNG& x, const Policy&) noexcept { return boost::math::tgamma1pm1(x); }
        template<typename Policy> inline idoubleNG gamma_p    (const idoubleNG& a, const idoubleNG& x, const Policy&) noexcept { return boost::math::gamma_p    (a, x); }
        template<typename Policy> inline idoubleNG gamma_q    (const idoubleNG& a, const idoubleNG& x, const Policy&) noexcept { return boost::math::gamma_q    (a, x); }
        template<typename Policy> inline idoubleNG gamma_p_inv(const idoubleNG& a, const idoubleNG& p, const Policy&) noexcept { return boost::math::gamma_p_inv(a, p); }
        template<typename Policy> inline idoubleNG gamma_q_inv(const idoubleNG& a, const idoubleNG& p, const Policy&) noexcept { return boost::math::gamma_q_inv(a, p); }
    }}

    // boost::serialization — QuantExt archives Real via `ar & x;`.
    #include <boost/serialization/split_free.hpp>
    BOOST_SERIALIZATION_SPLIT_FREE(idoubleNG)
    namespace boost { namespace serialization {
        template<class Archive>
        inline void save(Archive& ar, const idoubleNG& t, const unsigned int) { ar & t.val; }
        template<class Archive>
        inline void load(Archive& ar, idoubleNG& t, const unsigned int) {
            double v; ar & v; t = idoubleNG(v);
        }
    }}

    // ─── `namespace aadc` — the 1.x compat surface QL/ORE still spells ──────
    #include <immintrin.h>
    namespace aadc {
        // 1.x ExtFunc machinery. aadc-ng issue #408 retired the
        // ExternalFunction/ConstStateExtFunc base classes in favour of
        // ExtInParam/ExtOutParam + attachExtFuncBlock. The only QL/ORE user is
        // QuantExt's LgmRollbackExtFunc, whose registration sites are guarded
        // by `idouble::isRecording()`; these stubs keep it COMPILING while the
        // rollback stays on the generic (non-ext-func) path. Porting
        // lgmrollbackextfunc.hpp to a CRTP ComputeBlockT<Derived> is the real
        // fix and is NOT done here — see the report.
        class ConstStateExtFunc {
        public:
            virtual ~ConstStateExtFunc() = default;
        };
        template<typename ExtFuncPtr>
        inline void addConstStateExtFunction(const ExtFuncPtr&) {}
        using ExtFuncInScalarParam       = int;
        using ExtFuncInScalarParamValue  = int;
        using ExtFuncOutScalarParam      = int;
        using ExtFuncOutScalarParamValue = int;

        typedef aadcNG::AADCResult   AADCResult;
        typedef aadcNG::AADCArgument AADCArgument;

        // aadc-ng issue #332 DE-TEMPLATIZED AADCFunctions: recording no longer
        // depends on workspace layout, so the class carries no mmType. Keep the
        // 1.x-shaped alias template (call sites still write
        // `aadc::AADCFunctions<__m256d>`) and drop the argument on the right.
        template<typename MMType = __m256d>
        using AADCFunctions = aadcNG::AADCFunctions;

        // Likewise the workspace: it is now parameterised by a backend
        // DESCRIPTOR, not an element type. AADCScalarF64 is what
        // createWorkSpace() returns — aadc-ng is scalar by design, so the 1.x
        // mmType argument is ignored rather than mapped to a vector backend.
        template<typename MMType = __m256d>
        using AADCWorkSpace = aadcNG::AADCWorkSpace<aadcNG::AADCScalarF64>;

        // 1.x reported the AVX lane count. NG replay is scalar.
        template<typename MMType> inline constexpr int mmSize() { return 1; }

        // 1.x's branchless "which cell does this stochastic x fall in".
        // aadc-ng ships the same primitive as aadcNG::lower_bound, with both an
        // active (-> iintNG) and a passive (-> int64_t) overload.
        template<class A, class X>
        inline auto randomLowerBoundLinearSearch(const A& a, const X& x) noexcept {
            return aadcNG::lower_bound(a, x);
        }

        // NG's mark* methods take NO name argument (a name is attached
        // separately via markAsPrint), so the 1.x optional label is dropped.
        inline void markVariableAsRandomInput(idoubleNG& v, const char* = nullptr) noexcept { (void)v.markAsInput(); }
        inline void markVariableAsOutput     (idoubleNG& v, const char* = nullptr) noexcept { (void)v.markAsOutput(); }
        inline void markVariableAsDiff       (idoubleNG& v, const char* = nullptr) noexcept { (void)v.markAsDiff(); }
        inline void markVariableAsInputNoDiff(idoubleNG& v, const char* = nullptr) noexcept { (void)v.markAsInputNoDiff(); }
        template<typename T>
        inline T markVariableAsRandomInput(double v) noexcept { T t(v); (void)t.markAsInput(); return t; }
        template<typename T>
        inline T markVariableAsRandomInput(double v, const char*) noexcept { T t(v); (void)t.markAsInput(); return t; }

        // BRANCHLESS. The previous form read `x.val` raw and returned a fresh
        // untracked constant, which froze a branch on the tape AND was invisible
        // to getPassiveWarnings() -- it never went through extractPassiveValue,
        // so no counter fired and no file/line was recorded. Every call site is
        // on an active value: blackformula.cpp:123,262,745 (the intrinsic-value
        // indicator, `aadc::sign((forward - strike) * sign)`), sabr.cpp:332,365
        // (rho), analytichestonengine.cpp:498, choibasketengine.cpp:113,115.
        //
        // A bump that moved `forward - strike` across zero replayed the recorded
        // sign and pushed a zero adjoint through it, while a
        // getPassiveWarnings().empty() gate still passed. iIf keeps both the
        // value and the derivative live per lane.
        inline idoubleNG sign(const idoubleNG& x) noexcept {
            return iIf(x > 0.0, idoubleNG(1.0),
                       iIf(x < 0.0, idoubleNG(-1.0), idoubleNG(0.0)));
        }
        inline double sign(double v) noexcept {
            return v > 0.0 ? 1.0 : v < 0.0 ? -1.0 : 0.0;
        }
        // `a < b ? a : b` contextually converts an iboolNG to bool, which is
        // deleted by default and only compiles because AADCNG_ALLOW_TO_PASSIVE_BOOL
        // is set build-wide -- the conversion is then attributed to the synthetic
        // "iboolNG->bool" site with no file or line. That is a frozen branch per
        // call, on active operands: cubicinterpolation.hpp:673-721 runs these
        // over Kruger / Harmonic / FritschButland monotonicity filters on live
        // slopes. Overloads kept for plain arithmetic types, where `?:` is fine
        // and returning a reference avoids a copy.
        template<typename T,
                 typename = typename std::enable_if<std::is_arithmetic<T>::value>::type>
        inline const T& min(const T& a, const T& b) { return a < b ? a : b; }
        template<typename T,
                 typename = typename std::enable_if<std::is_arithmetic<T>::value>::type>
        inline const T& max(const T& a, const T& b) { return a > b ? a : b; }
        inline idoubleNG min(const idoubleNG& a, const idoubleNG& b) { return iIf(a < b, a, b); }
        inline idoubleNG max(const idoubleNG& a, const idoubleNG& b) { return iIf(a > b, a, b); }
        template<typename T, typename U> inline T min(const T& a, const U& b) { return T(a) < T(b) ? T(a) : T(b); }
        template<typename T, typename U> inline T max(const T& a, const U& b) { return T(a) > T(b) ? T(a) : T(b); }
    }
    // boost::math::distributions/normal.hpp must be included at GLOBAL scope,
    // not inside namespace aadc.
    #include <boost/math/distributions/normal.hpp>
    namespace aadc {
        // AD-aware N(x) = 0.5 * (1 + erf(x / sqrt(2))). aadc-ng has erf in its
        // AD catalog, so this identity keeps the tape chain intact end to end.
        // Routing through boost::math::cdf(...x.val...) instead would silently
        // strip AD and return a fresh untracked value — any caller doing
        // N(f(a)) * g(...) would then see a zero adjoint w.r.t. a.
        inline idoubleNG cdf_normal(const idoubleNG& x) noexcept {
            static const double INV_SQRT_2 = 1.0 / M_SQRT2;
            return 0.5 * (1.0 + std::erf(x * INV_SQRT_2));
        }
        inline double cdf_normal(double x) noexcept {
            return boost::math::cdf(boost::math::normal_distribution<double>(), x);
        }
    }

    // 1.x AADC_IF/AADC_ELSE/AADC_BRANCHLESS_FUNCTION branchless-if macros and
    // the debug hooks. NG collapses them to plain C++ control flow / no-ops.
    #define AADC_BRANCHLESS_FUNCTION
    #define AADC_IF(cond) if ((cond))
    #define AADC_ELSE else
    #define AADC_ELSE_IF(cond) else if ((cond))
    #define AADC_IF_END
    #define AADC_PRINT(...) ((void)0)
    #define AADCDebugInstrumentationOn()  ((void)0)
    #define AADCDebugInstrumentationOff() ((void)0)
    #define AADCDebugStart()              ((void)0)
    #define AADCDebugStop()               ((void)0)

    double DBG(const char * var, double x) noexcept;
    inline Real DBG(const char * var, const Real& x) { return DBG(var, x.val); }

    template<class Condition>
    inline bool AADC_QL_REQUIRE_HELPER(const Condition& c) {
      return bool(c);
    }
    template<>
    inline bool AADC_QL_REQUIRE_HELPER<iboolNG>(const iboolNG& c) {
      if (!CAADNG_Ctl_IsRecording()) {
        return bool(AAD_PASSIVE(c));
      }
      // NG spells the 1.x CAAD_iBoolVarIsRandom(&c.val) question as a member.
      if (c.isRandom()) {
        return true;
      }
      return c.val;
    }

    inline bool AAD_isRecording() {
      return CAADNG_Ctl_IsRecording();
    }

#else
    #define aadcboost boost
    #define AAD_PASSIVE(x) (x)
    #define AAD_PASSIVE_PTR(x) (x)
    #define AAD_PASSIVE_SAFE(x) (x)
    #define AAD_BRANCH(x) (x)

    typedef Real Real_Disambiguate; // used during AADC conversion script

    template<class Condition>
    inline bool AADC_QL_REQUIRE_HELPER(const Condition& c) {
      return bool(c);
    }

    inline bool AAD_isRecording() {
      return false;
    }

    typedef bool ibool;

    template<class T>
    inline T iIf(bool condition, const T& trueVal, const T& falseVal) {
        return condition ? trueVal : falseVal;
    }

#endif


#endif // quantlib_types_hpp
