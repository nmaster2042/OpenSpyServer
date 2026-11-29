#include "fft_processor.h"
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

FFTProcessor::FFTProcessor(size_t fftSize, int targetFps)
: fftSize_(fftSize), targetFps_(targetFps),
lastEmit_(std::chrono::steady_clock::now()) {
    rebuildPlan(fftSize);
}

FFTProcessor::~FFTProcessor() {
    std::lock_guard<std::mutex> lock(fftMutex_);
    if (plan_) fftwf_destroy_plan(plan_);
    if (in_) fftwf_free(in_);
    if (out_) fftwf_free(out_);
}

void FFTProcessor::rebuildPlan(size_t newSize) {
    if (newSize < 64) newSize = 64;
    if (newSize > 32768) newSize = 32768;

    if (plan_) fftwf_destroy_plan(plan_);
    if (in_) fftwf_free(in_);
    if (out_) fftwf_free(out_);

    fftSize_ = newSize;
    window_.resize(fftSize_);
    ringBuffer_.assign(fftSize_, {0.0f, 0.0f});
    bufferPos_ = 0;

    for (size_t i = 0; i < fftSize_; ++i) {
        window_[i] = 0.5f * (1.0f - std::cos(2.0f * static_cast<float>(M_PI) * i / (fftSize_ - 1)));
    }

    in_ = fftwf_alloc_complex(fftSize_);
    out_ = fftwf_alloc_complex(fftSize_);
    plan_ = fftwf_plan_dft_1d(static_cast<int>(fftSize_), in_, out_, FFTW_FORWARD, FFTW_ESTIMATE);
}

void FFTProcessor::setFFTSize(size_t newSize) {
    std::lock_guard<std::mutex> lock(fftMutex_);
    if (newSize != fftSize_ && newSize >= 64 && newSize <= 32768) {
        rebuildPlan(newSize);
    }
}

void FFTProcessor::setFFTOffset(float offsetDb) {
    std::lock_guard<std::mutex> lock(fftMutex_);
    offsetDb_ = offsetDb;
}

void FFTProcessor::setFFTRange(float rangeDb) {
    std::lock_guard<std::mutex> lock(fftMutex_);
    if (rangeDb > 1.0f) {
        rangeDb_ = rangeDb;
    }
}

bool FFTProcessor::process(const std::complex<float>* data, size_t numSamples, std::vector<uint8_t>& outBins) {
    if (!data || numSamples == 0) return false;

    std::lock_guard<std::mutex> lock(fftMutex_);

    for (size_t i = 0; i < numSamples; ++i) {
        ringBuffer_[bufferPos_] = data[i];
        bufferPos_ = (bufferPos_ + 1) % fftSize_;
    }

    auto now = std::chrono::steady_clock::now();
    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastEmit_).count();
    if (elapsedMs < (1000 / targetFps_)) {
        return false;
    }
    lastEmit_ = now;

    auto* cIn = reinterpret_cast<std::complex<float>*>(in_);
    auto* cOut = reinterpret_cast<const std::complex<float>*>(out_);

    for (size_t i = 0; i < fftSize_; ++i) {
        size_t idx = (bufferPos_ + i) % fftSize_;
        cIn[i] = ringBuffer_[idx] * window_[i];
    }

    fftwf_execute(plan_);

    outBins.resize(fftSize_);
    const float normFactor = 1.0f / static_cast<float>(fftSize_);
    const float minDb = offsetDb_ - rangeDb_;

    size_t half = fftSize_ / 2;
    for (size_t i = 0; i < fftSize_; ++i) {
        size_t fftIdx = (i + half) % fftSize_;
        float re = cOut[fftIdx].real() * normFactor;
        float im = cOut[fftIdx].imag() * normFactor;
        float power = (re * re) + (im * im) + 1e-20f;
        float db = 10.0f * std::log10(power);

        float normalized = std::clamp((db - minDb) / rangeDb_, 0.0f, 1.0f);
        outBins[i] = static_cast<uint8_t>(std::lrintf(normalized * 255.0f));
    }

    return true;
}
