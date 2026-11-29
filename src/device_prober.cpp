#include "device_prober.h"
#include <SoapySDR/Device.hpp>
#include <SoapySDR/Formats.hpp>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <cmath>

static std::string formatSampleRate(double rate) {
    std::ostringstream oss;
    if (rate >= 1e6) {
        double msps = rate / 1e6;
        if (std::abs(msps - std::round(msps)) < 1e-4) {
            oss << static_cast<int>(std::round(msps)) << " MSPS";
        } else {
            oss << std::fixed << std::setprecision(3) << msps;
            std::string s = oss.str();
            s.erase(s.find_last_not_of('0') + 1, std::string::npos);
            if (!s.empty() && s.back() == '.') s.pop_back();
            return s + " MSPS";
        }
    } else if (rate >= 1e3) {
        double ksps = rate / 1e3;
        if (std::abs(ksps - std::round(ksps)) < 1e-4) {
            oss << static_cast<int>(std::round(ksps)) << " kSPS";
        } else {
            oss << std::fixed << std::setprecision(2) << ksps << " kSPS";
        }
    } else {
        oss << static_cast<int>(std::round(rate)) << " SPS";
    }
    return oss.str();
}

std::string DeviceProber::findBiasTeeKey(SoapySDR::Device* dev) {
    if (!dev) return "";
    for (const auto& info : dev->getSettingInfo()) {
        if (info.key.find("bias") != std::string::npos || info.key.find("BIAS") != std::string::npos) {
            return info.key;
        }
    }
    return "";
}

void DeviceProber::listAllDevices() {
    auto results = SoapySDR::Device::enumerate();
    if (results.empty()) {
        std::cout << "No SoapySDR devices found.\n";
        return;
    }

    std::cout << "Found " << results.size() << " SoapySDR device(s):\n\n";

    for (size_t i = 0; i < results.size(); ++i) {
        const auto& devArgs = results[i];
        std::cout << "  [" << i << "] ";
        bool first = true;
        for (const auto& kv : devArgs) {
            if (!first) std::cout << " | ";
            std::cout << kv.first << "=" << kv.second;
            first = false;
        }
        std::cout << "\n";

        try {
            SoapySDR::Device* sdr = SoapySDR::Device::make(devArgs);
            if (!sdr) continue;

            // Antennas
            auto antennas = sdr->listAntennas(SOAPY_SDR_RX, 0);
            std::cout << "      - Antennas : ";
            if (antennas.empty()) {
                std::cout << "Default";
            } else {
                for (size_t a = 0; a < antennas.size(); ++a) {
                    if (a > 0) std::cout << ", ";
                    std::cout << antennas[a];
                }
            }
            std::cout << "\n";

            // Bias-Tee
            std::string biasKey = findBiasTeeKey(sdr);
            std::cout << "      - Bias-Tee : "
            << (biasKey.empty() ? "Not supported" : ("Supported (" + biasKey + ")")) << "\n";

            // Hardware AGC
            bool hasAgc = sdr->hasGainMode(SOAPY_SDR_RX, 0);
            std::cout << "      - HW AGC   : " << (hasAgc ? "Supported" : "Not supported") << "\n";

            // Gains
            auto gains = sdr->listGains(SOAPY_SDR_RX, 0);
            std::cout << "      - Gains    : ";
            if (gains.empty()) {
                std::cout << "None";
            } else {
                for (size_t g = 0; g < gains.size(); ++g) {
                    if (g > 0) std::cout << ", ";
                    std::cout << gains[g];
                }
            }
            std::cout << "\n";

            // Sample Rates (clean aligned grid, 5 columns per row)
            auto rates = sdr->listSampleRates(SOAPY_SDR_RX, 0);
            std::sort(rates.begin(), rates.end());
            std::cout << "      - Rates    : ";
            if (rates.empty()) {
                std::cout << "Unknown\n";
            } else {
                if (rates.size() > 1) {
                    std::cout << formatSampleRate(rates.front()) << " -> "
                    << formatSampleRate(rates.back())
                    << " (" << rates.size() << " values)\n";
                } else {
                    std::cout << formatSampleRate(rates.front()) << "\n";
                }

                if (rates.size() > 1) {
                    const size_t cols = 5;
                    for (size_t r = 0; r < rates.size(); ++r) {
                        if (r % cols == 0) {
                            std::cout << "                   ";
                        }
                        std::cout << std::left << std::setw(12) << formatSampleRate(rates[r]);
                        if ((r + 1) % cols == 0 || r + 1 == rates.size()) {
                            std::cout << "\n";
                        }
                    }
                }
            }

            SoapySDR::Device::unmake(sdr);
        } catch (const std::exception& e) {
            std::cout << "      - Error probing device: " << e.what() << "\n";
        }
        std::cout << "\n";
    }
}
