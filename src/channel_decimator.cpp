#include "channel_decimator.h"
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

ChannelDecimator::~ChannelDecimator() {
    std::lock_guard<std::mutex> lock(mutex_);
    cleanup();
}

void ChannelDecimator::cleanup() {
    if (nco_) {
        nco_crcf_destroy(nco_);
        nco_ = nullptr;
    }
    for (auto& filt : halfbandFilters_) {
        if (filt) resamp2_crcf_destroy(filt);
    }
    halfbandFilters_.clear();
}

void ChannelDecimator::configure(uint32_t stage, double freqOffsetHz, double sampleRate) {
    std::lock_guard<std::mutex> lock(mutex_);

    stage = std::min<uint32_t>(stage, 12);

    bool rebuildFilters = (stage != currentStage_) || (halfbandFilters_.size() != stage);
    currentStage_ = stage;
    currentOffsetHz_ = freqOffsetHz;
    currentSampleRate_ = sampleRate;

    if (rebuildFilters) {
        cleanup();
        for (uint32_t i = 0; i < currentStage_; ++i) {
            halfbandFilters_.push_back(resamp2_crcf_create(5, 0.0f, 60.0f));
        }
    }

    if (std::abs(currentOffsetHz_) > 0.5 && currentSampleRate_ > 0.0) {
        if (!nco_) {
            nco_ = nco_crcf_create(LIQUID_NCO);
        }
        // Positive frequency step for nco_crcf_mix_block_down to shift +offsetHz down to 0 Hz
        float dphi = static_cast<float>(2.0 * M_PI * (currentOffsetHz_ / currentSampleRate_));
        nco_crcf_set_frequency(nco_, dphi);
    } else if (nco_) {
        nco_crcf_destroy(nco_);
        nco_ = nullptr;
    }
}

void ChannelDecimator::process(const std::complex<float>* inData, size_t numSamples,
                               std::vector<std::complex<float>>& outSamples) {
    std::lock_guard<std::mutex> lock(mutex_);
    outSamples.clear();
    if (!inData || numSamples == 0) return;

    if (currentStage_ == 0 && !nco_) {
        outSamples.assign(inData, inData + numSamples);
        return;
    }

    const std::complex<float>* workPtr = inData;
    if (nco_) {
        scratchA_.resize(numSamples);
        nco_crcf_mix_block_down(nco_,
                                const_cast<liquid_float_complex*>(reinterpret_cast<const liquid_float_complex*>(inData)),
                                reinterpret_cast<liquid_float_complex*>(scratchA_.data()),
                                static_cast<unsigned int>(numSamples));
        workPtr = scratchA_.data();
    }

    if (currentStage_ == 0) {
        outSamples.assign(workPtr, workPtr + numSamples);
        return;
    }

    scratchB_.assign(workPtr, workPtr + numSamples);
    size_t currentLen = numSamples;

    for (uint32_t s = 0; s < currentStage_; ++s) {
        size_t outLen = currentLen / 2;
        if (outLen == 0) break;

        scratchA_.resize(outLen);
        liquid_float_complex* inStage = reinterpret_cast<liquid_float_complex*>(scratchB_.data());
        liquid_float_complex* outStage = reinterpret_cast<liquid_float_complex*>(scratchA_.data());

        for (size_t i = 0; i < outLen; ++i) {
            resamp2_crcf_decim_execute(halfbandFilters_[s], &inStage[i * 2], &outStage[i]);
        }

        std::swap(scratchA_, scratchB_);
        currentLen = outLen;
    }

    outSamples.assign(scratchB_.begin(), scratchB_.begin() + currentLen);
}
