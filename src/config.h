#pragma once

#include <string>
#include <cstdint>

struct ServerConfig {
    std::string configFile = "openspyserver.conf";
    std::string bindHost = "0.0.0.0";
    uint16_t bindPort = 5555;
    std::string deviceArgs = "";
    std::string antenna = "";
    bool biasTee = false;
    bool enableAGC = false;
    double maxSampleRate = 0.0;
    double initialFrequency = 100000000.0;
    double initialGain = 10.0;
    bool allowControl = true;
    int maxClients = 10;
    bool listDevicesOnly = false;
    bool useTimestamps = true;

    bool load(int argc, char* argv[]);
    void printHelp(const char* progName) const;
    bool parseFile(const std::string& filename);
    bool parseCLI(int argc, char* argv[], bool& shouldExit);
};
