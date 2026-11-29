#pragma once

#include <string>
#include <SoapySDR/Device.hpp>

class DeviceProber {
public:
    static void listAllDevices();
    static std::string findBiasTeeKey(SoapySDR::Device* dev);
};
