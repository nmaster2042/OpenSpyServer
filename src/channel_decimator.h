#pragma once

#include <vector>
#include <complex>
#include <cstdint>
#include <mutex>
#include <liquid/liquid.h>

class ChannelDecimator {
public:
    ChannelDecimator() = default;
    ~ChannelDecimator();

    // Updates decimation stage (0 = bypass/Full IQ) and VFO frequency offset in Hz
    void configure(uint32_t stage, double freqOffsetHz, double sampleRate);

    // Processes input CF32 samples and appends decimated/shifted samples to outSamples
    void process(const std::complex<float>* inData, size_t numSamples,
                 std::vector<std::complex<float>>& outSamples);

    uint32_t getStage() const { return currentStage_; }

private:
    void cleanup();

    std::mutex mutex_;
    uint32_t currentStage_ = 0;
    double currentOffsetHz_ = 0.0;
    double currentSampleRate_ = 0.0;

    nco_crcf nco_ = nullptr;
    std::vector<resamp2_crcf> halfbandFilters_;
    std::vector<std::complex<float>> scratchA_;
    std::vector<std::complex<float>> scratchB_;
};
