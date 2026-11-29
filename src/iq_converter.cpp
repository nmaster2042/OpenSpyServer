#include "iq_converter.h"
#include <algorithm>
#include <cmath>
#include <cstring>

uint32_t IQConverter::convert(const std::complex<float>* data, size_t numSamples,
                              uint32_t format, float digitalGainFactor,
                              uint32_t adcResolution,
                              std::vector<uint8_t>& outBuffer,
                              uint16_t& appliedGainDb) {
    appliedGainDb = 0;

    if (format == SPYSERVER_STREAM_FORMAT_FLOAT) {
        size_t byteSize = numSamples * sizeof(std::complex<float>);
        outBuffer.resize(byteSize);
        std::memcpy(outBuffer.data(), data, byteSize);
        return SPYSERVER_MSG_TYPE_FLOAT_IQ;
    }

    if (format == SPYSERVER_STREAM_FORMAT_INT24) {
        float scale = 1.0f * digitalGainFactor;
        appliedGainDb = static_cast<uint16_t>(std::max(0.0f, std::round(20.0f * std::log10(scale))));

        outBuffer.resize(numSamples * 6);
        uint8_t* out = outBuffer.data();

        for (size_t i = 0; i < numSamples; ++i) {
            float real = std::clamp(data[i].real() * scale, -1.0f, 1.0f);
            float imag = std::clamp(data[i].imag() * scale, -1.0f, 1.0f);

            int32_t i24 = static_cast<int32_t>(std::lrintf(real * 8388607.0f));
            int32_t q24 = static_cast<int32_t>(std::lrintf(imag * 8388607.0f));

            out[i * 6 + 0] = static_cast<uint8_t>(i24 & 0xFF);
            out[i * 6 + 1] = static_cast<uint8_t>((i24 >> 8) & 0xFF);
            out[i * 6 + 2] = static_cast<uint8_t>((i24 >> 16) & 0xFF);

            out[i * 6 + 3] = static_cast<uint8_t>(q24 & 0xFF);
            out[i * 6 + 4] = static_cast<uint8_t>((q24 >> 8) & 0xFF);
            out[i * 6 + 5] = static_cast<uint8_t>((q24 >> 16) & 0xFF);
        }
        return SPYSERVER_MSG_TYPE_INT24_IQ;
    }

    if (format == SPYSERVER_STREAM_FORMAT_INT16) {
        float adcGain = (adcResolution >= 24) ? 16.0f : 1.0f;
        float scale = adcGain * digitalGainFactor;
        appliedGainDb = static_cast<uint16_t>(std::max(0.0f, std::round(20.0f * std::log10(scale))));

        outBuffer.resize(numSamples * 2 * sizeof(int16_t));
        auto* out = reinterpret_cast<int16_t*>(outBuffer.data());

        for (size_t i = 0; i < numSamples; ++i) {
            float real = std::clamp(data[i].real() * scale, -1.0f, 1.0f);
            float imag = std::clamp(data[i].imag() * scale, -1.0f, 1.0f);
            out[i * 2]     = static_cast<int16_t>(std::lrintf(real * 32767.0f));
            out[i * 2 + 1] = static_cast<int16_t>(std::lrintf(imag * 32767.0f));
        }
        return SPYSERVER_MSG_TYPE_INT16_IQ;
    }

    // SPYSERVER_STREAM_FORMAT_UINT8 (unsigned 8-bit centered on 128)
    float adcGain = 1.0f;
    if (adcResolution >= 24) adcGain = 4096.0f;
    else if (adcResolution >= 16) adcGain = 256.0f;
    else if (adcResolution >= 12) adcGain = 4.0f;

    float scale = adcGain * digitalGainFactor;
    appliedGainDb = static_cast<uint16_t>(std::max(0.0f, std::round(20.0f * std::log10(scale))));

    outBuffer.resize(numSamples * 2 * sizeof(uint8_t));
    uint8_t* out = outBuffer.data();

    for (size_t i = 0; i < numSamples; ++i) {
        float real = std::clamp(data[i].real() * scale, -1.0f, 1.0f);
        float imag = std::clamp(data[i].imag() * scale, -1.0f, 1.0f);

        int r8 = static_cast<int>(std::lrintf(real * 127.0f)) + 128;
        int i8 = static_cast<int>(std::lrintf(imag * 127.0f)) + 128;

        out[i * 2]     = static_cast<uint8_t>(std::clamp(r8, 0, 255));
        out[i * 2 + 1] = static_cast<uint8_t>(std::clamp(i8, 0, 255));
    }
    return SPYSERVER_MSG_TYPE_UINT8_IQ;
}
