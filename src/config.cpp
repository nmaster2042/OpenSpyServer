#include "config.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>

namespace {
    std::string trim(const std::string& str) {
        size_t first = str.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return "";
        size_t last = str.find_last_not_of(" \t\r\n");
        return str.substr(first, (last - first + 1));
    }

    std::string toLower(std::string str) {
        std::transform(str.begin(), str.end(), str.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        return str;
    }

    bool parseBool(const std::string& val) {
        std::string v = toLower(trim(val));
        return (v == "1" || v == "true" || v == "yes" || v == "on");
    }
}

bool ServerConfig::load(int argc, char* argv[]) {
    // 1. Pre-scan CLI for -c / --config so we load the right config file first
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "-c" || arg == "--config") && (i + 1 < argc)) {
            configFile = argv[i + 1];
        }
    }

    // 2. Load configuration file if it exists
    parseFile(configFile);

    // 3. Apply CLI arguments so they override config file values
    bool shouldExit = false;
    if (!parseCLI(argc, argv, shouldExit)) {
        return false;
    }

    return true;
}

void ServerConfig::printHelp(const char* progName) const {
    std::cout << "OpenSpyServer - Open-source SoapySDR SpyServer-compatible streaming server\n\n"
    << "Usage: " << progName << " [options]\n\n"
    << "Options:\n"
    << "  -c, --config <path>      Path to configuration file (default: openspyserver.conf)\n"
    << "  -b, --bind <ip>          IP address to bind to (default: 0.0.0.0)\n"
    << "  -p, --port <port>        TCP port to listen on (default: 5555)\n"
    << "  -d, --device <args>      SoapySDR device arguments (e.g. \"driver=rtlsdr\")\n"
    << "  -a, --antenna <name>     Antenna port name (e.g. \"RX1\", \"LNAW\")\n"
    << "      --bias-tee           Enable hardware Bias-Tee power (if supported)\n"
    << "      --agc                Enable hardware Automatic Gain Control (default: OFF)\n"
    << "  -l, --list-devices       List available SoapySDR devices and exit\n"
    << "  -r, --rate <hz>          Maximum sample rate in Hz (0 = hardware max)\n"
    << "  -f, --freq <hz>          Initial center frequency in Hz (default: 100000000)\n"
    << "  -g, --gain <db>          Initial hardware gain in dB (default: 10)\n"
    << "  -n, --no-control         Disable frequency/gain control for all clients\n"
    << "      --no-timestamp       Disable timestamps in log output (for systemd/journald)\n"
    << "  -h, --help               Show this help message and exit\n"
    << std::endl;
}

bool ServerConfig::parseFile(const std::string& filename) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        return false;
    }

    std::string line;
    int lineNum = 0;
    while (std::getline(file, line)) {
        lineNum++;
        size_t commentPos = line.find_first_of("#;");
        if (commentPos != std::string::npos) {
            line = line.substr(0, commentPos);
        }

        line = trim(line);
        if (line.empty()) continue;

        size_t eqPos = line.find('=');
        if (eqPos == std::string::npos) {
            std::cerr << "[Config] Warning: Invalid syntax at line " << lineNum << " in " << filename << std::endl;
            continue;
        }

        std::string key = toLower(trim(line.substr(0, eqPos)));
        std::string val = trim(line.substr(eqPos + 1));

        if (val.size() >= 2 && ((val.front() == '"' && val.back() == '"') ||
            (val.front() == '\'' && val.back() == '\''))) {
            val = val.substr(1, val.size() - 2);
            }

            try {
                if (key == "bind_host") bindHost = val;
                else if (key == "bind_port") bindPort = static_cast<uint16_t>(std::stoi(val));
                else if (key == "device_args") deviceArgs = val;
                else if (key == "antenna") antenna = val;
                else if (key == "bias_tee") biasTee = parseBool(val);
                else if (key == "enable_agc") enableAGC = parseBool(val);
                else if (key == "maximum_sample_rate") maxSampleRate = std::stod(val);
                else if (key == "initial_frequency") initialFrequency = std::stod(val);
                else if (key == "initial_gain") initialGain = std::stod(val);
                else if (key == "allow_control") allowControl = parseBool(val);
                else if (key == "maximum_clients") maxClients = std::stoi(val);
                else {
                    std::cerr << "[Config] Warning: Unknown key '" << key << "' at line " << lineNum << std::endl;
                }
            } catch (const std::exception& e) {
                std::cerr << "[Config] Error parsing value for '" << key << "' at line " << lineNum << ": " << e.what() << std::endl;
            }
    }

    return true;
}

bool ServerConfig::parseCLI(int argc, char* argv[], bool& shouldExit) {
    shouldExit = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "-h" || arg == "--help") {
            printHelp(argv[0]);
            shouldExit = true;
            return true;
        } else if (arg == "-l" || arg == "--list-devices") {
            listDevicesOnly = true;
            shouldExit = true;
            return true;
        } else if (arg == "-c" || arg == "--config") {
            if (++i < argc) configFile = argv[i];
            else { std::cerr << "Error: " << arg << " requires a path.\n"; return false; }
        } else if (arg == "-b" || arg == "--bind") {
            if (++i < argc) bindHost = argv[i];
            else { std::cerr << "Error: " << arg << " requires an IP address.\n"; return false; }
        } else if (arg == "-p" || arg == "--port") {
            if (++i < argc) bindPort = static_cast<uint16_t>(std::stoi(argv[i]));
            else { std::cerr << "Error: " << arg << " requires a port number.\n"; return false; }
        } else if (arg == "-d" || arg == "--device") {
            if (++i < argc) deviceArgs = argv[i];
            else { std::cerr << "Error: " << arg << " requires device arguments.\n"; return false; }
        } else if (arg == "-a" || arg == "--antenna") {
            if (++i < argc) antenna = argv[i];
            else { std::cerr << "Error: " << arg << " requires an antenna name.\n"; return false; }
        } else if (arg == "--bias-tee") {
            biasTee = true;
        } else if (arg == "--agc") {
            enableAGC = true;
        } else if (arg == "-r" || arg == "--rate") {
            if (++i < argc) maxSampleRate = std::stod(argv[i]);
            else { std::cerr << "Error: " << arg << " requires a sample rate in Hz.\n"; return false; }
        } else if (arg == "-f" || arg == "--freq") {
            if (++i < argc) initialFrequency = std::stod(argv[i]);
            else { std::cerr << "Error: " << arg << " requires a frequency in Hz.\n"; return false; }
        } else if (arg == "-g" || arg == "--gain") {
            if (++i < argc) initialGain = std::stod(argv[i]);
            else { std::cerr << "Error: " << arg << " requires a gain in dB.\n"; return false; }
        } else if (arg == "-n" || arg == "--no-control") {
            allowControl = false;
        } else if (arg == "--no-timestamp") {
            useTimestamps = false;
        } else {
            std::cerr << "Unknown option: " << arg << "\nUse --help for usage information.\n";
            return false;
        }
    }

    return true;
}
