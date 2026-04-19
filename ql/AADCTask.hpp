#pragma once

#include <ql/types.hpp>
#include <vector>
#include <string>
#include <map>
#include <unordered_map>
#include <ql/time/date.hpp>

#ifdef AADC_QL
#include <aadc/idouble.h>
#include <aadc/aadc.h>

typedef __m256d mmType;

enum AADCTask {
    AADCTaskNone,
    AADCTaskT0Pricing,
    AADCTaskCurveBuilding,
    AADCXVAAMCRisk,
    AADCAMCValuationEngine,
    AADCTaskIncrementalPricing,
    AADCTaskSensitivityKernel
  };

  //! Type of market input for type-aware handling
  enum AADCMarketInputType {
    AADCInputDiscountFactor,  //!< DF - accepts zero rate, converts with exp(-r*t)
    AADCInputQuote,           //!< FX, vol, etc. - accepts raw value
    AADCInputFixing,          //!< Index fixing - accepts raw value
    AADCInputVolatility       //!< Vol surface point - accepts raw vol value
  };

  class AADCKernelInputOutputRegistry {
    public:

    void reset() {
      aadc_kernel.reset();
      inputs.clear();
      input_values.clear();
      input_times.clear();
      input_types.clear();
      input_idoubles.clear();
      input_index.clear();
      input_index_str.clear();
      outputs.clear();
      curves_outputs.clear();
      curve_grid.clear();
      task = AADCTaskNone;
      markIRQuotes = false;
      second_amc_step = false;
      qr_decomposition_time = 0.0;
      amc_1st_path_time = 0.0;

      netting_set_cva.clear();
      netting_set_dva.clear();
      num_original_samples = 0;
      warnings.clear();
    }

    AADCTask task = AADCTaskNone;
    bool markIRQuotes = false;  //!< When true, AADCLoader marks IR quotes as AADC inputs (for xVA)

    std::shared_ptr<aadc::AADCFunctions<mmType> > aadc_kernel;


    std::vector<std::pair<std::string, aadc::AADCArgument>> inputs;
    std::vector<double> input_values; // DF values used during recording
    std::vector<double> input_times;  // time-to-maturity for each DF (using curve's day count)
    std::vector<AADCMarketInputType> input_types; // type of each input (DF, Quote, Fixing)

    // incremental pricing: owned idouble values for markAsInput
    std::vector<idouble> input_idoubles;
    // dedup for incremental pricing: (curveId, dateSerial) -> index in input_idoubles
    std::map<std::pair<std::string, int>, size_t> input_index;
    // string-keyed dedup (general: works for DFs, vols, etc.)
    std::unordered_map<std::string, size_t> input_index_str;

    std::vector<std::pair<std::string, aadc::AADCResult>> outputs;

    std::map<std::string, std::vector<aadc::AADCResult>> curves_outputs;
    std::vector<QuantLib::Date> curve_grid;

    double qr_decomposition_time;
    double amc_1st_path_time;


    // paramters for xVA AMC simulation
    bool second_amc_step;

    std::map<std::string, aadc::AADCResult> netting_set_cva, netting_set_dva;

    uint64_t num_original_samples = 0;
    uint64_t sobol_direction = 0;
    long seed = 0;

    // warnings collected during recording (e.g. missing curveId)
    std::vector<std::string> warnings;

  };

  inline AADCKernelInputOutputRegistry& AADCKernelInputOutputRegistryInstance() {
      static AADCKernelInputOutputRegistry instance;
      return instance;
  }

  //! Register a market value as AADC input during kernel recording.
  //! Handles dedup via string key, markAsInput(), and registry bookkeeping.
  //! Returns registered idouble (possibly reusing a previous registration for same key).
  //! Caller must check isRecording() and task before calling.
  inline idouble aadcRegisterMarketInput(
      idouble value,
      const std::string& inputKey,      // dedup key + display name
      AADCMarketInputType type,
      double time = 0.0                 // for DF->zero rate conversion; 0 for vols/quotes
  ) {
      auto& registry = AADCKernelInputOutputRegistryInstance();
      auto it = registry.input_index_str.find(inputKey);
      if (it != registry.input_index_str.end()) {
          return registry.input_idoubles[it->second];
      }
      size_t idx = registry.input_idoubles.size();
      registry.input_idoubles.push_back(value);
      auto arg = registry.input_idoubles.back().markAsInput();
      registry.input_index_str[inputKey] = idx;
      registry.inputs.push_back({inputKey, arg});
      registry.input_values.push_back(value.val);  // metadata only, not on tape
      registry.input_times.push_back(time);
      registry.input_types.push_back(type);
      return registry.input_idoubles.back();
  }

#endif // AADC_QL
