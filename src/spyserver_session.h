#pragma once

#include <asio.hpp>
#include <atomic>
#include <vector>
#include <complex>
#include <mutex>
#include <cstdint>
#include "spyserver_protocol.h"
#include "iq_converter.h"
#include "channel_decimator.h"

class ServerManager;

class SpyServerSession {
public:
    SpyServerSession(asio::ip::tcp::socket socket, ServerManager& manager);
    ~SpyServerSession();

    void run();
    bool isStreaming() const { return clientStreaming_.load(); }

    void sendClientSync();
    void pushIQData(const std::complex<float>* data, size_t numSamples);
    void pushFFTData(const std::vector<uint8_t>& fftBins);

private:
    void sendMessage(uint32_t messageType, uint32_t streamType, const void* body, uint32_t bodySize);
    void sendDeviceInfo();
    void handleCommand(uint32_t commandType, const std::vector<uint8_t>& body);
    void updateDecimator();

    asio::ip::tcp::socket socket_;
    ServerManager& manager_;
    IQConverter iqConverter_;
    ChannelDecimator decimator_;

    std::mutex sendMutex_;
    std::atomic<bool> clientStreaming_{false};
    std::atomic<uint32_t> streamingMode_{SPYSERVER_STREAM_TYPE_IQ};
    std::atomic<uint32_t> iqFormat_{SPYSERVER_STREAM_FORMAT_INT16};
    std::atomic<uint32_t> decimationStage_{0};
    std::atomic<double> iqCenterFreq_{0.0};
    std::atomic<float> digitalGainFactor_{1.0f};

    uint32_t statusSequenceNumber_ = 0;
    uint32_t iqSequenceNumber_ = 0;
    uint32_t fftSequenceNumber_ = 0;
};
