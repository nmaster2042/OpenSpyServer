#pragma once

#include <SoapySDR/Device.hpp>
#include <SoapySDR/Formats.hpp>
#include <string>
#include <vector>
#include <complex>
#include <atomic>
#include <thread>
#include <functional>
#include <cstdint>
#include "config.h"

class SDRDevice {
public:
    using IQCallback = std::function<void(const std::complex<float>*, size_t)>;

    SDRDevice() = default;
    ~SDRDevice();

    static void listDevices();

    bool open(const ServerConfig& config);
    void close();

    void startStream(IQCallback callback);
    void stopStream();
    bool isStreaming() const { return isStreaming_.load(); }

    void setFrequency(double freqHz);
    void setGain(double gainDb);

    double getSampleRate() const { return sampleRate_; }
    double getFrequency() const { return centerFreq_; }
    double getMinFrequency() const { return minFreq_; }
    double getMaxFrequency() const { return maxFreq_; }
    double getMaxGain() const { return maxGain_; }
    uint32_t getCurrentGain() const { return currentGain_; }
    uint32_t getADCResolution() const { return adcResolution_; }
    uint32_t getDeviceSerial() const { return deviceSerial_; }
    std::string getHardwareKey() const;

private:
    SoapySDR::Device* device_ = nullptr;
    std::atomic<bool> isStreaming_{false};
    std::thread streamThread_;

    double sampleRate_ = 2000000.0;
    double centerFreq_ = 100000000.0;
    double minFreq_ = 1000000.0;
    double maxFreq_ = 1700000000.0;
    double maxGain_ = 40.0;
    uint32_t currentGain_ = 10;
    uint32_t adcResolution_ = 16;
    uint32_t deviceSerial_ = 0x12345678;
    bool enableAGC_ = false;
};
