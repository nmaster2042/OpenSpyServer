#include "channel_decimator.h"
#include <cmath>
#include <algorithm>
#include <cstring>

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
    if (polyDecim_) {
        firdecim_crcf_destroy(polyDecim_);
        polyDecim_ = nullptr;
    }
    remainder_.clear();
}

void ChannelDecimator::configure(uint32_t stage, double freqOffsetHz, double sampleRate) {
    std::lock_guard<std::mutex> lock(mutex_);

    // Clamp stage to maximum 10 (2^10 = 1024x decimation)
    stage = std::min<uint32_t>(stage, 10);
    uint32_t factor = (stage > 0) ? (1u << stage) : 1u;

    bool rebuildFilter = (stage != currentStage_) ||
    (stage > 0 && polyDecim_ == nullptr);

    currentStage_ = stage;
    decimationFactor_ = factor;
    currentOffsetHz_ = freqOffsetHz;
    currentSampleRate_ = sampleRate;

    if (rebuildFilter) {
        if (polyDecim_) {
            firdecim_crcf_destroy(polyDecim_);
            polyDecim_ = nullptr;
        }
        remainder_.clear();

        if (decimationFactor_ > 1) {
            // Polyphase FIR decimator: M = decimationFactor_, semi-length m = 4 (8*M taps), 60 dB stop-band
            polyDecim_ = firdecim_crcf_create_kaiser(decimationFactor_, 4, 60.0f);
        }
    }

    if (std::abs(currentOffsetHz_) > 0.5 && currentSampleRate_ > 0.0) {
        if (!nco_) {
            nco_ = nco_crcf_create(LIQUID_NCO);
        }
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

    // Fast path: Full IQ (no decimation and no frequency offset)
    if (decimationFactor_ == 1 && !nco_) {
        outSamples.assign(inData, inData + numSamples);
        return;
    }

    // Fast path: Frequency shift only (stage == 0)
    if (decimationFactor_ == 1 && nco_) {
        outSamples.resize(numSamples);
        nco_crcf_mix_block_down(nco_,
                                const_cast<liquid_float_complex*>(reinterpret_cast<const liquid_float_complex*>(inData)),
                                reinterpret_cast<liquid_float_complex*>(outSamples.data()),
                                static_cast<unsigned int>(numSamples));
        return;
    }

    // Step 1: Frequency shift (NCO) at full input rate into workBuffer_ (after any leftover samples)
    size_t remSize = remainder_.size();
    workBuffer_.resize(remSize + numSamples);
    if (remSize > 0) {
        std::memcpy(workBuffer_.data(), remainder_.data(), remSize * sizeof(std::complex<float>));
    }

    if (nco_) {
        nco_crcf_mix_block_down(nco_,
                                const_cast<liquid_float_complex*>(reinterpret_cast<const liquid_float_complex*>(inData)),
                                reinterpret_cast<liquid_float_complex*>(workBuffer_.data() + remSize),
                                static_cast<unsigned int>(numSamples));
    } else {
        std::memcpy(workBuffer_.data() + remSize, inData, numSamples * sizeof(std::complex<float>));
    }

    // Step 2: Block polyphase FIR decimation on exact multiples of decimationFactor_
    size_t totalAvailable = workBuffer_.size();
    size_t numOutBlocks = totalAvailable / decimationFactor_;
    size_t consumed = numOutBlocks * decimationFactor_;
    size_t leftover = totalAvailable - consumed;

    if (numOutBlocks > 0 && polyDecim_) {
        outSamples.resize(numOutBlocks);
        firdecim_crcf_execute_block(polyDecim_,
                                    reinterpret_cast<liquid_float_complex*>(workBuffer_.data()),
                                    static_cast<unsigned int>(numOutBlocks),
                                    reinterpret_cast<liquid_float_complex*>(outSamples.data()));
    }

    // Save any unaligned tail samples (< decimationFactor_) for the next block
    if (leftover > 0) {
        remainder_.assign(workBuffer_.begin() + consumed, workBuffer_.end());
    } else {
        remainder_.clear();
    }
}
