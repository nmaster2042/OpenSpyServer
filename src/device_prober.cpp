#include "device_prober.h"
#include <iostream>
#include <vector>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <SoapySDR/Types.hpp>

std::string DeviceProber::findBiasTeeKey(SoapySDR::Device* dev) {
    if (!dev) return "";
    for (const auto& info : dev->getSettingInfo()) {
        std::string keyLower = info.key;
        std::transform(keyLower.begin(), keyLower.end(), keyLower.begin(),
                       [](unsigned char c) { return std::tolower(c); });

        if (keyLower.find("bias") != std::string::npos) {
            return info.key;
        }
    }
    return "";
}

void DeviceProber::listAllDevices() {
    SoapySDR::KwargsList devices = SoapySDR::Device::enumerate();
    if (devices.empty()) {
        std::cout << "No SoapySDR devices found." << std::endl;
        return;
    }

    std::cout << "Found " << devices.size() << " SoapySDR device(s):\n" << std::endl;
    const std::vector<std::string> priorityKeys = {"driver", "label", "product", "serial"};

    for (size_t i = 0; i < devices.size(); ++i) {
        std::cout << "  [" << i << "] ";
        const auto& devMap = devices[i];
        bool first = true;

        for (const auto& key : priorityKeys) {
            auto it = devMap.find(key);
            if (it != devMap.end() && !it->second.empty()) {
                if (!first) std::cout << " | ";
                std::cout << it->first << "=" << it->second;
                first = false;
            }
        }

        for (const auto& pair : devMap) {
            if (pair.first == "available") continue;
            if (std::find(priorityKeys.begin(), priorityKeys.end(), pair.first) == priorityKeys.end()) {
                if (!first) std::cout << " | ";
                std::cout << pair.first << "=" << pair.second;
                first = false;
            }
        }
        std::cout << std::endl;

        try {
            SoapySDR::Device* dev = SoapySDR::Device::make(devMap);
            if (dev) {

                // 1. Antennas
                auto antennas = dev->listAntennas(SOAPY_SDR_RX, 0);
                std::cout << "      - Antennas : ";
                if (antennas.empty()) {
                    std::cout << "Default";
                } else {
                    for (size_t a = 0; a < antennas.size(); ++a) {
                        std::cout << antennas[a] << (a + 1 < antennas.size() ? ", " : "");
                    }
                }
                std::cout << std::endl;

                // 2. Bias-Tee
                std::string biasKey = findBiasTeeKey(dev);
                std::cout << "      - Bias-Tee : "
                << (biasKey.empty() ? "Not supported" : "Supported (" + biasKey + ")")
                << std::endl;

                // 3. Hardware AGC & Gain Stages
                bool hasAGC = dev->hasGainMode(SOAPY_SDR_RX, 0);
                std::cout << "      - HW AGC   : " << (hasAGC ? "Supported" : "Not supported") << std::endl;

                auto gains = dev->listGains(SOAPY_SDR_RX, 0);
                if (!gains.empty()) {
                    std::cout << "      - Gains    : ";
                    for (size_t g = 0; g < gains.size(); ++g) {
                        std::cout << gains[g] << (g + 1 < gains.size() ? ", " : "");
                    }
                    std::cout << std::endl;
                }

                std::cout << "      - Rates    : ";
                auto rates = dev->listSampleRates(SOAPY_SDR_RX, 0);
                if (!rates.empty()) {
                    std::sort(rates.begin(), rates.end());
                    for (size_t r = 0; r < rates.size(); ++r) {
                        std::cout << (rates[r] / 1e6) << " MSPS (" << static_cast<uint64_t>(rates[r]) << ")";
                        if (r + 1 < rates.size()) std::cout << ", ";
                    }
                } else {
                    auto ranges = dev->getSampleRateRange(SOAPY_SDR_RX, 0);
                    if (!ranges.empty()) {
                        std::cout << (ranges.front().minimum() / 1e6) << " - "
                        << (ranges.back().maximum() / 1e6) << " MSPS (continuous)";
                    } else {
                        std::cout << "Unknown";
                    }
                }
                std::cout << std::endl;

                SoapySDR::Device::unmake(dev);
            }
        } catch (...) {
            std::cout << "      - Status   : Busy or unable to probe capabilities" << std::endl;
        }
        std::cout << std::endl;
    }
}
