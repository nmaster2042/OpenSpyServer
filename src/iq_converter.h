#pragma once

#include <vector>
#include <complex>
#include <cstdint>
#include "spyserver_protocol.h"

class IQConverter {
public:
    // Converts CF32 samples into the target SpyServer wire format,
    // outputs the applied digital gain in dB, and returns the matching MessageType
    uint32_t convert(const std::complex<float>* data, size_t numSamples,
                     uint32_t format, float digitalGainFactor,
                     uint32_t adcResolution,
                     std::vector<uint8_t>& outBuffer,
                     uint16_t& appliedGainDb);
};
