#include "server_manager.h"
#include "spyserver_session.h"
#include "logger.h"
#include <thread>
#include <memory>

ServerManager::ServerManager(SDRDevice& sdr, bool allowControl)
: sdr_(sdr), allowControl_(allowControl), fftProcessor_(2048, 15) {}

void ServerManager::addClient(asio::ip::tcp::socket socket) {
    auto session = std::make_shared<SpyServerSession>(std::move(socket), *this);
    std::thread([session]() {
        session->run();
    }).detach();
}

bool ServerManager::registerClient(SpyServerSession* session) {
    std::lock_guard<std::mutex> lock(mutex_);
    clients_.insert(session);
    if (allowControl_ && masterClient_ == nullptr) {
        masterClient_ = session;
        Logger::info("Manager", "Client assigned MASTER control.");
    } else {
        Logger::info("Manager", "Client connected in READ-ONLY mode (Total clients: " +
        std::to_string(clients_.size()) + ").");
    }
    return true;
}

void ServerManager::unregisterClient(SpyServerSession* session) {
    bool masterChanged = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        clients_.erase(session);
        if (masterClient_ == session) {
            masterClient_ = nullptr;
            if (allowControl_ && !clients_.empty()) {
                masterClient_ = *clients_.begin();
                masterChanged = true;
            }
        }
        Logger::info("Manager", "Client removed. Active clients: " + std::to_string(clients_.size()));
    }

    if (masterChanged) {
        Logger::info("Manager", "MASTER control transferred to next client.");
        broadcastSync();
    }
    updateStreamingState();
}

bool ServerManager::hasControl(const SpyServerSession* session) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return allowControl_ && (masterClient_ == session);
}

void ServerManager::broadcastSync() {
    std::vector<SpyServerSession*> snapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot.assign(clients_.begin(), clients_.end());
    }
    for (auto* client : snapshot) {
        client->sendClientSync();
    }
}

void ServerManager::updateStreamingState() {
    bool anyStreaming = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto* client : clients_) {
            if (client->isStreaming()) {
                anyStreaming = true;
                break;
            }
        }
    }

    if (anyStreaming && !sdr_.isStreaming()) {
        sdr_.startStream([this](const std::complex<float>* data, size_t numSamples) {
            std::vector<uint8_t> fftBins;
            bool hasNewFFT = fftProcessor_.process(data, numSamples, fftBins);

            std::vector<SpyServerSession*> snapshot;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                snapshot.assign(clients_.begin(), clients_.end());
            }

            for (auto* client : snapshot) {
                if (hasNewFFT) {
                    client->pushFFTData(fftBins);
                }
                client->pushIQData(data, numSamples);
            }
        });
    } else if (!anyStreaming && sdr_.isStreaming()) {
        sdr_.stopStream();
    }
}
