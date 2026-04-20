/* -*- mode: c++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */

/*
 Copyright (C) 2024 Quaternion Risk Management Ltd
 All rights reserved.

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

/*! \file aadcquote.hpp
    \brief Quote wrapper that marks value as AADC input on first access
*/

#ifndef quantlib_aadc_quote_hpp
#define quantlib_aadc_quote_hpp

#include <ql/quote.hpp>
#include <ql/patterns/observable.hpp>
#include <ql/AADCTask.hpp>
#include <utility>

namespace QuantLib {

    //! Quote wrapper that marks the underlying value as AADC input on first access
    /*! Used to lazily mark FX rates and other quote values as AADC inputs
        when they are actually used during pricing.
    */
    class AADCQuote : public Quote, public Observer {
      public:
        AADCQuote(Handle<Quote> underlying, std::string inputId)
        : underlying_(std::move(underlying)), inputId_(std::move(inputId)) {
            registerWith(underlying_);
        }

        void update() override {
            notifyObservers();
        }

        Real value() const override {
            Real val = underlying_->value();

            if (idouble::isRecording() && !marked_) {
                auto& registry = AADCKernelInputOutputRegistryInstance();
                if (registry.task == AADCTaskIncrementalPricing) {
                    // Check if already marked (by another AADCQuote with same inputId)
                    auto key = std::make_pair(inputId_, 0);  // 0 for FX (no date dimension)
                    auto it = registry.input_index.find(key);
                    if (it == registry.input_index.end()) {
                        size_t idx = registry.input_idoubles.size();
                        registry.input_idoubles.push_back(val);
                        auto arg = registry.input_idoubles.back().markAsInput();
                        registry.input_index[key] = idx;
                        registry.inputs.emplace_back(inputId_, arg);
                        registry.input_values.push_back(val.val);
                        registry.input_times.push_back(0.0);  // No time for quotes
                        registry.input_types.push_back(AADCInputQuote);
                        val = registry.input_idoubles.back();
                    } else {
                        val = registry.input_idoubles[it->second];
                    }
                    marked_ = true;
                }
            }
            return val;
        }

        bool isValid() const override {
            return underlying_->isValid();
        }

      private:
        Handle<Quote> underlying_;
        std::string inputId_;
        mutable bool marked_ = false;
    };

}

#endif
