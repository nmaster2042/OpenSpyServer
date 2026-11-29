#pragma once

#include <asio.hpp>
#include <set>
#include <mutex>
#include <vector>
#include <complex>
#include <cstdint>
#include "sdr_device.h"
#include "fft_processor.h"

class SpyServerSession;

class ServerManager {
public:
    ServerManager(SDRDevice& sdr, bool allowControl);

    void addClient(asio::ip::tcp::socket socket);
    bool registerClient(SpyServerSession* session);
    void unregisterClient(SpyServerSession* session);

    bool hasControl(const SpyServerSession* session) const;
    void broadcastSync();

    void updateStreamingState();
    SDRDevice& getSDR() { return sdr_; }
    size_t getFFTSize() const { return fftProcessor_.getFFTSize(); }
    void setFFTSize(size_t newSize) { fftProcessor_.setFFTSize(newSize); }
    void setFFTOffset(float offsetDb) { fftProcessor_.setFFTOffset(offsetDb); }
    void setFFTRange(float rangeDb) { fftProcessor_.setFFTRange(rangeDb); }

private:
    SDRDevice& sdr_;
    bool allowControl_;
    FFTProcessor fftProcessor_;
    std::vector<uint8_t> fftBins_;
    mutable std::mutex mutex_;
    std::set<SpyServerSession*> clients_;
    std::vector<SpyServerSession*> clientSnapshot_;
    SpyServerSession* masterClient_ = nullptr;
};
