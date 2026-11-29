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

    // Processes input CF32 samples and fills outSamples using block polyphase decimation
    void process(const std::complex<float>* inData, size_t numSamples,
                 std::vector<std::complex<float>>& outSamples);

    uint32_t getStage() const { return currentStage_; }

private:
    void cleanup();

    std::mutex mutex_;
    uint32_t currentStage_ = 0;
    uint32_t decimationFactor_ = 1;
    double currentOffsetHz_ = 0.0;
    double currentSampleRate_ = 0.0;

    nco_crcf nco_ = nullptr;
    firdecim_crcf polyDecim_ = nullptr;

    std::vector<std::complex<float>> remainder_;
    std::vector<std::complex<float>> workBuffer_;
};
