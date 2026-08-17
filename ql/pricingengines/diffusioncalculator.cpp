/* -*- mode: c++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */

/*
 Copyright (C) 2025 AcadiaSoft, Inc.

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

#include <ql/math/comparison.hpp>
#include <ql/math/distributions/normaldistribution.hpp>
#include <ql/pricingengines/bacheliercalculator.hpp>
#include <ql/pricingengines/blackcalculator.hpp>
#include <ql/pricingengines/blackformula.hpp>
#include <ql/pricingengines/diffusioncalculator.hpp>
namespace QuantLib {

    Real convertNormalToShiftedLogNormalVol(
        Real forward, Real strike, Real ttm, Real nVol, Real displacement) {
        QL_REQUIRE(!close_enough(forward, 0.0), "forward is 0.0, can not convert normal vol to shifted lognormal vol");
        auto optionType = AAD_PASSIVE(forward > strike) ? Option::Type::Put : Option::Type::Call;
        Real premium = AAD_PASSIVE(bachelierBlackFormula(optionType, strike, forward, nVol * std::sqrt(ttm)));
        Real slnVol =
            AAD_PASSIVE(blackFormulaImpliedStdDev(optionType, strike, forward, premium, 1.0, displacement, nVol / forward ));
        return slnVol / sqrt(ttm);
    }

    Real convertShiftedLognormalToNormalVol(
        Real forward, Real strike, Real ttm, Real slnVol, Real displacement) {
        auto optionType = AAD_PASSIVE(forward > strike) ? Option::Type::Put : Option::Type::Call;
        Real price = AAD_PASSIVE(blackFormula(optionType, strike, forward, slnVol * std::sqrt(ttm), 1.0, displacement));
        Real nVol = AAD_PASSIVE(bachelierBlackFormulaImpliedVol(optionType, strike, forward, ttm, price));
        return nVol;
    }

    Real convertShiftedLognormalToShiftedLognormalVol(
        Real forward, Real strike, Real ttm, Real slnVol, Real oldDisplacement,
        Real newDisplacement) {
        if (close_enough(oldDisplacement, newDisplacement))
            return slnVol;
        auto optionType = AAD_PASSIVE(forward > strike) ? Option::Type::Put : Option::Type::Call;
        Real price = AAD_PASSIVE(blackFormula(optionType, strike, forward, slnVol, 1.0, oldDisplacement));
        Real newSlnVol =
            AAD_PASSIVE(blackFormulaImpliedStdDev(optionType, strike, forward, price, 1.0, newDisplacement));
        return newSlnVol / sqrt(ttm);
    }

    std::tuple<Real, VolatilityType, Real>
    convertInputVolatility(DiffusionModelType outputModelType,
                           Real outputDisplacement,
                           VolatilityType inputVolType,
                           Real inputDisplacement,
                           Real inputVol,
                           Real forward,
                           Real strike,
                           Real t) {
        if (outputModelType == DiffusionModelType::AsInputVolatilityType){
            return std::make_tuple(inputVol, inputVolType, inputDisplacement);
        }

        auto targetVolType = outputModelType == DiffusionModelType::Black ?
                                 VolatilityType::ShiftedLognormal :
                                 VolatilityType::Normal;
        auto targetDisplacement =
            outputModelType == DiffusionModelType::Black ? outputDisplacement : Real(0.0);


        if (inputVolType == VolatilityType::ShiftedLognormal &&
            targetVolType == VolatilityType::Normal) {
            Real slnVol = inputVol;
            Real nVol =
                convertShiftedLognormalToNormalVol(forward, strike, t, slnVol, inputDisplacement);
            return std::make_tuple(nVol, VolatilityType::Normal, targetDisplacement);
        }

        if (inputVolType == VolatilityType::Normal &&
            targetVolType == VolatilityType::ShiftedLognormal) {
            Real nVol = inputVol;
            Real slnVol =
                convertNormalToShiftedLogNormalVol(forward, strike, t, nVol, targetDisplacement);
            return std::make_tuple(slnVol, VolatilityType::ShiftedLognormal, targetDisplacement);
        }

        if (inputVolType == VolatilityType::ShiftedLognormal &&
            targetVolType == VolatilityType::ShiftedLognormal &&
            !close_enough(inputDisplacement, targetDisplacement)) {
            // need to convert the vol to the new displacement
            Real slnVol = inputVol;
            Real newSlnVol = convertShiftedLognormalToShiftedLognormalVol(
                forward, strike, t, slnVol, inputDisplacement, targetDisplacement);
            return std::make_tuple(newSlnVol, VolatilityType::ShiftedLognormal,
                                   targetDisplacement);
        }

        return std::make_tuple(inputVol, targetVolType, targetDisplacement);
    }

    // Convert the given implied volatility to the implied volatility of the target model type
    // (Black, Bachelier, or AsInputVolatilityType i.e no conversion)
    std::tuple<Real, VolatilityType, Real>
    convertInputVolatility(DiffusionModelType outputModelType,
                                       Real displacement,
                                       QuantLib::ext::shared_ptr<BlackVolTermStructure> volTS,
                                       Real forward,
                                       Real strike,
                                       Real t) {
        return convertInputVolatility(outputModelType, displacement, volTS->volType(),
                                      AAD_PASSIVE(volTS->shift()), AAD_PASSIVE(volTS->blackVol(t, strike)), forward, strike,
                                      t);
    }

    std::tuple<Real, VolatilityType, Real>
    convertInputVariance(DiffusionModelType outputModelType,
                         Real displacement,
                         QuantLib::ext::shared_ptr<BlackVolTermStructure> volTS,
                         Real forward,
                         Real strike,
                         Real t) {

        auto [vol, volType, outputDisplacement] =
            convertInputVolatility(outputModelType, displacement, volTS, forward, strike, t);
        return std::make_tuple(vol * vol * t, volType, outputDisplacement);
    }


    DiffusionCalculator::DiffusionCalculator(const ext::shared_ptr<StrikedTypePayoff>& p,
                                     Real forward,
                                     Real stdDev,
                                     Real discount,
                                     VolatilityType vType,
                                     Real displacement)
    {
        switch(vType){
            case ShiftedLognormal:
                impl_ = std::make_unique<BlackCalculator>(p, forward, stdDev, discount, displacement);
                break;
            case Normal:
                impl_ = std::make_unique<BachelierCalculator>(p, forward, stdDev, discount);
                break;
            default:
                QL_FAIL("unknown volatility type");
        }
    }

    DiffusionCalculator::DiffusionCalculator(Option::Type optionType,
                                     Real strike,
                                     Real forward,
                                     Real stdDev,
                                     Real discount, 
                                     VolatilityType vType,
                                     Real displacement)
    {
        switch(vType){
            case ShiftedLognormal:
                impl_ = std::make_unique<BlackCalculator>(optionType, strike, forward, stdDev, discount, displacement);
                break;
            case Normal:
                impl_ = std::make_unique<BachelierCalculator>(optionType, strike, forward, stdDev, discount);
                break;
            default:
                QL_FAIL("unknown volatility type");
        }
    }
}
