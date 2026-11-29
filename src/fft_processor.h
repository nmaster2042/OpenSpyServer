#pragma once

#include <vector>
#include <complex>
#include <cstdint>
#include <mutex>
#include <chrono>
#include <fftw3.h>

class FFTProcessor {
public:
    explicit FFTProcessor(size_t fftSize = 1024, int targetFps = 15);
    ~FFTProcessor();

    void setFFTSize(size_t newSize);
    void setFFTOffset(float offsetDb);
    void setFFTRange(float rangeDb);

    bool process(const std::complex<float>* data, size_t numSamples, std::vector<uint8_t>& outBins);
    size_t getFFTSize() const { return fftSize_; }

private:
    void rebuildPlan(size_t newSize);

    size_t fftSize_;
    int targetFps_;
    float offsetDb_ = 0.0f;
    float rangeDb_ = 120.0f;
    std::chrono::steady_clock::time_point lastEmit_;

    std::vector<float> window_;
    std::vector<std::complex<float>> ringBuffer_;
    size_t bufferPos_ = 0;

    fftwf_complex* in_ = nullptr;
    fftwf_complex* out_ = nullptr;
    fftwf_plan plan_ = nullptr;
    std::mutex fftMutex_;
};
