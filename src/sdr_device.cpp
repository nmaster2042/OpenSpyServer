#include "sdr_device.h"
#include "device_prober.h"
#include "logger.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <functional>
#include <climits>
#include <chrono>

SDRDevice::~SDRDevice() {
    close();
}

bool SDRDevice::open(const ServerConfig& config) {
    if (!config.deviceArgs.empty()) {
        Logger::info("SDR", "Opening device with args: '" + config.deviceArgs + "'");
        device_ = SoapySDR::Device::make(config.deviceArgs);
    } else {
        SoapySDR::KwargsList devices = SoapySDR::Device::enumerate();
        if (devices.empty()) {
            Logger::error("SDR", "No SoapySDR devices found!");
            return false;
        }
        device_ = SoapySDR::Device::make(devices.front());
    }

    if (!device_) {
        Logger::error("SDR", "Failed to open SoapySDR device.");
        return false;
    }

    auto hwInfo = device_->getHardwareInfo();
    auto it = hwInfo.find("serial");
    if (it != hwInfo.end() && !it->second.empty()) {
        try {
            uint64_t fullSerial = std::stoull(it->second, nullptr, 16);
            deviceSerial_ = static_cast<uint32_t>(fullSerial & 0xFFFFFFFF);
        } catch (...) {
            deviceSerial_ = static_cast<uint32_t>(std::hash<std::string>{}(it->second));
        }
    } else {
        deviceSerial_ = static_cast<uint32_t>(std::hash<std::string>{}(getHardwareKey()));
    }

    auto availableAntennas = device_->listAntennas(SOAPY_SDR_RX, 0);
    if (!config.antenna.empty()) {
        if (std::find(availableAntennas.begin(), availableAntennas.end(), config.antenna) != availableAntennas.end()) {
            device_->setAntenna(SOAPY_SDR_RX, 0, config.antenna);
            Logger::info("SDR", "Antenna port set to: " + config.antenna);
        } else {
            Logger::error("SDR", "Requested antenna '" + config.antenna + "' not supported.");
        }
    } else if (!availableAntennas.empty()) {
        Logger::info("SDR", "Using default antenna: " + device_->getAntenna(SOAPY_SDR_RX, 0));
    }

    std::string biasKey = DeviceProber::findBiasTeeKey(device_);
    if (!biasKey.empty()) {
        device_->writeSetting(biasKey, config.biasTee ? "true" : "false");
        Logger::info("SDR", "Bias-Tee (" + biasKey + ") set to: " + (config.biasTee ? "ON" : "OFF"));
    } else if (config.biasTee) {
        Logger::error("SDR", "Bias-Tee requested, but not supported by this SDR.");
    }

    // Configure Hardware AGC (disabled by default if supported for deterministic manual gain control)
    enableAGC_ = config.enableAGC;
    if (device_->hasGainMode(SOAPY_SDR_RX, 0)) {
        device_->setGainMode(SOAPY_SDR_RX, 0, enableAGC_);
        Logger::info("SDR", std::string("Hardware AGC set to: ") + (enableAGC_ ? "ON" : "OFF"));
    } else if (enableAGC_) {
        Logger::error("SDR", "Hardware AGC requested, but this SDR driver does not support gain mode.");
    }

    auto freqRanges = device_->getFrequencyRange(SOAPY_SDR_RX, 0);
    if (!freqRanges.empty()) {
        minFreq_ = freqRanges.front().minimum();
        maxFreq_ = freqRanges.back().maximum();
    }

    maxGain_ = device_->getGainRange(SOAPY_SDR_RX, 0).maximum();

    // Detect true ADC resolution generically using fullScale reported by SoapySDR
    double fullScale = 0.0;
    std::string nativeFormat = device_->getNativeStreamFormat(SOAPY_SDR_RX, 0, fullScale);
    if (fullScale > 1.0) {
        adcResolution_ = static_cast<uint32_t>(std::round(std::log2(fullScale))) + 1;
    } else if (nativeFormat.find("8") != std::string::npos) {
        adcResolution_ = 8;
    } else if (nativeFormat.find("24") != std::string::npos || nativeFormat.find("32") != std::string::npos) {
        adcResolution_ = 24;
    } else {
        adcResolution_ = 16;
    }

    double limitRate = (config.maxSampleRate > 0.0) ? config.maxSampleRate : 1e12;
    double bestRate = 0.0;
    auto rates = device_->listSampleRates(SOAPY_SDR_RX, 0);
    if (!rates.empty()) {
        for (double r : rates) {
            if (r <= limitRate && r > bestRate) bestRate = r;
        }
        sampleRate_ = (bestRate == 0.0) ? rates.front() : bestRate;
    } else {
        auto rateRanges = device_->getSampleRateRange(SOAPY_SDR_RX, 0);
        if (!rateRanges.empty()) sampleRate_ = std::min(rateRanges.back().maximum(), limitRate);
    }

    centerFreq_ = std::max(minFreq_, std::min(maxFreq_, config.initialFrequency));
    device_->setSampleRate(SOAPY_SDR_RX, 0, sampleRate_);
    device_->setFrequency(SOAPY_SDR_RX, 0, centerFreq_);

    // Force initial gain application through setGain() so multi-stage gain distribution runs
    currentGain_ = UINT32_MAX;
    setGain(config.initialGain);

    std::ostringstream oss;
    oss << "Opened " << getHardwareKey() << " | Rate: " << sampleRate_ / 1e6 << " MSPS"
    << " | ADC: " << adcResolution_ << "-bit | Freq: " << centerFreq_ / 1e6 << " MHz";
    Logger::info("SDR", oss.str());
    return true;
}

void SDRDevice::close() {
    stopStream();
    if (device_) {
        SoapySDR::Device::unmake(device_);
        device_ = nullptr;
        Logger::info("SDR", "Hardware device closed cleanly.");
    }
}

void SDRDevice::startStream(IQCallback callback) {
    if (isStreaming_ || !device_) return;
    isStreaming_ = true;

    streamThread_ = std::thread([this, callback]() {
        Logger::info("Stream", "Starting RX stream (CF32)...");
        SoapySDR::Stream* rxStream = device_->setupStream(SOAPY_SDR_RX, SOAPY_SDR_CF32);
        if (!rxStream) {
            Logger::error("Stream", "Failed to setup RX stream!");
            isStreaming_ = false;
            return;
        }

        device_->activateStream(rxStream);

        // Re-apply AGC mode and gain stages after stream activation (some drivers reset tuner registers on start)
        if (device_->hasGainMode(SOAPY_SDR_RX, 0)) {
            device_->setGainMode(SOAPY_SDR_RX, 0, enableAGC_);
        }
        uint32_t savedGain = currentGain_;
        currentGain_ = UINT32_MAX;
        setGain(savedGain);

        const size_t numElems = 8192;
        std::vector<std::complex<float>> buffer(numElems);
        void* buffs[] = { buffer.data() };
        int flags = 0;
        long long timeNs = 0;

        size_t overflowCount = 0;
        auto lastOverflowLog = std::chrono::steady_clock::now();

        while (isStreaming_) {
            int ret = device_->readStream(rxStream, buffs, numElems, flags, timeNs, 100000);
            if (ret == SOAPY_SDR_OVERFLOW) {
                overflowCount++;
                auto now = std::chrono::steady_clock::now();
                if (std::chrono::duration_cast<std::chrono::seconds>(now - lastOverflowLog).count() >= 1) {
                    Logger::error("Stream", "USB Overflow detected (" + std::to_string(overflowCount) +
                    " dropped blocks in last second - network write too slow)");
                    overflowCount = 0;
                    lastOverflowLog = now;
                }
            } else if (ret > 0 && callback) {
                callback(buffer.data(), static_cast<size_t>(ret));
            }
        }

        device_->deactivateStream(rxStream);
        device_->closeStream(rxStream);
        Logger::info("Stream", "RX stream stopped.");
    });
}

void SDRDevice::stopStream() {
    if (!isStreaming_) return;
    isStreaming_ = false;
    if (streamThread_.joinable()) {
        streamThread_.join();
    }
}

void SDRDevice::setFrequency(double freqHz) {
    if (!device_) return;
    double targetFreq = std::max(minFreq_, std::min(maxFreq_, freqHz));

    // Ignore redundant frequency commands from clients
    if (std::abs(targetFreq - centerFreq_) < 1.0) return;

    centerFreq_ = targetFreq;
    device_->setFrequency(SOAPY_SDR_RX, 0, centerFreq_);
    Logger::info("SDR", "Frequency tuned to: " + std::to_string(static_cast<uint64_t>(centerFreq_)) + " Hz");
}

void SDRDevice::setGain(double gainDb) {
    if (!device_) return;
    uint32_t targetGain = static_cast<uint32_t>(std::max(0.0, std::min(maxGain_, gainDb)));

    // Ignore redundant gain commands
    if (targetGain == currentGain_) return;
    currentGain_ = targetGain;

    auto stages = device_->listGains(SOAPY_SDR_RX, 0);
    std::string stageLog;

    if (stages.size() > 1 && maxGain_ > 0.0) {
        // Distribute normalized gain proportionally across all hardware gain stages
        double ratio = static_cast<double>(currentGain_) / maxGain_;
        for (const auto& stage : stages) {
            auto range = device_->getGainRange(SOAPY_SDR_RX, 0, stage);
            double stageGain = range.minimum() + ratio * (range.maximum() - range.minimum());
            device_->setGain(SOAPY_SDR_RX, 0, stage, stageGain);
            stageLog += " " + stage + "=" + std::to_string(static_cast<int>(device_->getGain(SOAPY_SDR_RX, 0, stage)));
        }
    } else {
        device_->setGain(SOAPY_SDR_RX, 0, static_cast<double>(currentGain_));
    }

    Logger::info("SDR", "Gain set to: " + std::to_string(currentGain_) + " dB" + stageLog);
}

std::string SDRDevice::getHardwareKey() const {
    return device_ ? device_->getHardwareKey() : "Unknown";
}

void SDRDevice::listDevices() {
    DeviceProber::listAllDevices();
}
