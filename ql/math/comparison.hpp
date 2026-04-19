/* -*- mode: c++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */

/*
 Copyright (C) 2003, 2004, 2005, 2007 StatPro Italia srl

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

/*! \file comparison.hpp
    \brief floating-point comparisons
*/

#ifndef quantlib_comparison_hpp
#define quantlib_comparison_hpp

#include <ql/types.hpp>
#include <ql/shared_ptr.hpp>

namespace QuantLib {

    /*! Follows somewhat the advice of Knuth on checking for floating-point
        equality. The closeness relationship is:
        \f[
        \mathrm{close}(x,y,n) \equiv |x-y| \leq \varepsilon |x|
                              \wedge |x-y| \leq \varepsilon |y|
        \f]
        where \f$ \varepsilon \f$ is \f$ n \f$ times the machine accuracy;
        \f$ n \f$ equals 42 if not given.
    */
    ibool close(Real x, Real y);
    ibool close(Real x, Real y, Size n);

    /*! Follows somewhat the advice of Knuth on checking for floating-point
        equality. The closeness relationship is:
        \f[
        \mathrm{close}(x,y,n) \equiv |x-y| \leq \varepsilon |x|
                                \vee |x-y| \leq \varepsilon |y|
        \f]
        where \f$ \varepsilon \f$ is \f$ n \f$ times the machine accuracy;
        \f$ n \f$ equals 42 if not given.
    */
    ibool close_enough(Real x, Real y);
    ibool close_enough(Real x, Real y, Size n);


    // inline definitions

    // Branchless close/close_enough returning ibool. The original QL code used
    // if/else with AAD_BRANCH which froze branches during AADC recording. These
    // versions compose with iIf and other active-mode predicates without
    // triggering stochastic ibool→bool conversions.

    inline ibool close(Real x, Real y) {
        using namespace aadcBoolOps;
        Real diff = std::fabs(x-y);
        constexpr double tolerance = 42.0 * QL_EPSILON;
        Real scale = std::max(std::fabs(x), std::fabs(y));
        return ibool(diff <= Real(tolerance) * scale)
            || ibool(diff < Real(tolerance * tolerance));
    }

    inline ibool close(Real x, Real y, Size n) {
        using namespace aadcBoolOps;
        Real diff = std::fabs(x-y), tolerance = Real(n * QL_EPSILON);
        Real scale = std::max(std::fabs(x), std::fabs(y));
        return ibool(diff <= tolerance * scale)
            || ibool(diff < tolerance * tolerance);
    }

    inline ibool close_enough(Real x, Real y) {
        using namespace aadcBoolOps;
        Real diff = std::fabs(x-y);
        constexpr double tolerance = 42.0 * QL_EPSILON;
        Real scale = std::max(std::fabs(x), std::fabs(y));
        return ibool(diff <= Real(tolerance) * scale)
            || ibool(diff < Real(tolerance * tolerance));
    }

    inline ibool close_enough(Real x, Real y, Size n) {
        using namespace aadcBoolOps;
        Real diff = std::fabs(x-y), tolerance = Real(n * QL_EPSILON);
        Real scale = std::max(std::fabs(x), std::fabs(y));
        return ibool(diff <= tolerance * scale)
            || ibool(diff < tolerance * tolerance);
    }



    //! compare two objects by date
    /*! There is no generic implementation of this struct.
        Template specializations will have to be defined for
        each needed type (see CashFlow for an example.)
    */
    template <class T> struct earlier_than;

    /* partial specialization for shared pointers, forwarding to their
       pointees. */
    template <class T>
    struct earlier_than<ext::shared_ptr<T> > {
        bool operator()(const ext::shared_ptr<T>& x,
                        const ext::shared_ptr<T>& y) const {
            return earlier_than<T>()(*x,*y);
        }
    };

}


#endif
