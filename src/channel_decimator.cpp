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
            // Fast stages (m=3, 50 dB) for wideband decimation; sharp stages (m=5, 65 dB) for the final 2 stages
            bool isFinalStage = (i + 2 >= currentStage_);
            unsigned int m = isFinalStage ? 5 : 3;
            float as = isFinalStage ? 65.0f : 50.0f;
            halfbandFilters_.push_back(resamp2_crcf_create(m, 0.0f, as));
        }
    }

    if (std::abs(currentOffsetHz_) > 0.5 && currentSampleRate_ > 0.0) {
        if (!nco_) {
            nco_ = nco_crcf_create(LIQUID_NCO);
        }
        // Check if we can pre-decimate by 2 before NCO when offset fits well inside +/- Fs/4
        double effectiveRate = currentSampleRate_;
        if (currentStage_ >= 2 && std::abs(currentOffsetHz_) < (currentSampleRate_ * 0.20)) {
            effectiveRate = currentSampleRate_ / 2.0;
        }
        float dphi = static_cast<float>(2.0 * M_PI * (currentOffsetHz_ / effectiveRate));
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

    // Fast path: frequency shift only (stage == 0)
    if (currentStage_ == 0 && nco_) {
        outSamples.resize(numSamples);
        nco_crcf_mix_block_down(nco_,
                                const_cast<liquid_float_complex*>(reinterpret_cast<const liquid_float_complex*>(inData)),
                                reinterpret_cast<liquid_float_complex*>(outSamples.data()),
                                static_cast<unsigned int>(numSamples));
        return;
    }

    bool preDecimateBeforeNCO = (nco_ != nullptr) &&
    (currentStage_ >= 2) &&
    (std::abs(currentOffsetHz_) < (currentSampleRate_ * 0.20));

    size_t currentLen = numSamples;
    uint32_t startStage = 0;

    if (preDecimateBeforeNCO) {
        // Run stage 0 decimation first to halve the sample rate before running the NCO
        size_t outLen = currentLen / 2;
        if (outLen == 0) return;

        scratchA_.resize(outLen);
        const liquid_float_complex* inStage = reinterpret_cast<const liquid_float_complex*>(inData);
        liquid_float_complex* outStage = reinterpret_cast<liquid_float_complex*>(scratchA_.data());

        for (size_t i = 0; i < outLen; ++i) {
            resamp2_crcf_decim_execute(halfbandFilters_[0], const_cast<liquid_float_complex*>(&inStage[i * 2]), &outStage[i]);
        }

        scratchB_.resize(outLen);
        nco_crcf_mix_block_down(nco_,
                                reinterpret_cast<liquid_float_complex*>(scratchA_.data()),
                                reinterpret_cast<liquid_float_complex*>(scratchB_.data()),
                                static_cast<unsigned int>(outLen));
        currentLen = outLen;
        startStage = 1;
    } else if (nco_) {
        scratchB_.resize(numSamples);
        nco_crcf_mix_block_down(nco_,
                                const_cast<liquid_float_complex*>(reinterpret_cast<const liquid_float_complex*>(inData)),
                                reinterpret_cast<liquid_float_complex*>(scratchB_.data()),
                                static_cast<unsigned int>(numSamples));
    } else {
        scratchB_.assign(inData, inData + numSamples);
    }

    // Run remaining 2:1 half-band decimation stages
    for (uint32_t s = startStage; s < currentStage_; ++s) {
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
