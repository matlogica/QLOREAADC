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


#ifdef AADC_QL
#include <aadc/idouble.h>
#include <aadc/aadc_std_type_traits.h>
#include <aadc/ibool.h>
#include <aadc/icomplex.h>

// Override AADC_USER_ASSERT so AADC_ASSERT throws QuantLib::Error instead of
// std::runtime_error. QL tests catch QuantLib::Error specifically.
// Forward-declare the helper here (ql/errors.hpp includes types.hpp, so we can't include it).
namespace QuantLib {
    class Error;
    void AADC_QL_throw_error(const char* file, long line, const std::string& msg);
}
#define AADC_USER_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::ostringstream _aadc_ql_msg; \
            _aadc_ql_msg << msg; \
            ::QuantLib::AADC_QL_throw_error(__FILE__, __LINE__, _aadc_ql_msg.str()); \
        } \
    } while(0)

#include <aadc/errors.h>
#include <aadc/aadc_std_vector.h>
#include <numeric>
#include <sstream>

typedef idouble Real; // define it globally
typedef ibool QLBool; // define it globally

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
#include <aadc/aadc_passive.h>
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
    #include <aadc/aadc_boost.h>
    #include <aadc/aadc_random.h>

    // used during AADC conversion script
    inline idouble Real_Disambiguate(const idouble& x) { return x; }
    inline idouble Real_Disambiguate(const double& x) { return x; }

    double DBG(const char * var, double x) noexcept;
    inline Real DBG(const char * var, const Real& x) { return DBG(var, x.val); }

    template<class Condition>
    inline bool AADC_QL_REQUIRE_HELPER(const Condition& c) {
      return bool(c);
    }
    template<>
    inline bool AADC_QL_REQUIRE_HELPER<ibool>(const ibool& c) {
      if (!idouble::isRecording()) {
        return AAD_PASSIVE_SAFE(c);
      }
      if (CAAD_iBoolVarIsRandom(&c.val)) {
        return true;
      }
      return c.val;
    }

    inline bool AAD_isRecording() {
      return idouble::isRecording();
    }

#else
    #define aadcboost boost
    #define AAD_PASSIVE(x) (x)
    #define AAD_PASSIVE_PTR(x) (x)
    #define AAD_PASSIVE_SAFE(x) (x)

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
