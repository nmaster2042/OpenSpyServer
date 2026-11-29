#include "spyserver_session.h"
#include "server_manager.h"
#include "logger.h"
#include <cmath>
#include <cstring>
#include <algorithm>

SpyServerSession::SpyServerSession(asio::ip::tcp::socket socket, ServerManager& manager)
: socket_(std::move(socket)), manager_(manager) {
    iqCenterFreq_ = manager_.getSDR().getFrequency();
    decimatedBuffer_.reserve(8192);
    iqOutBuffer_.reserve(65536);
}

SpyServerSession::~SpyServerSession() {
    clientStreaming_ = false;
    stopWriter();
}

void SpyServerSession::stopWriter() {
    sessionActive_ = false;
    txCv_.notify_all();
    if (txThread_.joinable()) {
        txThread_.join();
    }
}

void SpyServerSession::writerLoop() {
    try {
        while (sessionActive_) {
            std::vector<uint8_t> packet;
            {
                std::unique_lock<std::mutex> lock(txMutex_);
                txCv_.wait(lock, [this]() { return !txQueue_.empty() || !sessionActive_; });
                if (!sessionActive_ && txQueue_.empty()) break;

                packet = std::move(txQueue_.front());
                txQueue_.pop_front();
            }

            if (!packet.empty()) {
                asio::write(socket_, asio::buffer(packet.data(), packet.size()));
            }
        }
    } catch (...) {
        sessionActive_ = false;
        clientStreaming_ = false;
        asio::error_code ec;
        socket_.close(ec);
    }
}

void SpyServerSession::run() {
    if (!manager_.registerClient(this)) {
        return;
    }

    try {
        socket_.set_option(asio::ip::tcp::no_delay(true));
        std::string remoteIp = socket_.remote_endpoint().address().to_string();
        Logger::info("Network", "Client connected from " + remoteIp);

        txThread_ = std::thread(&SpyServerSession::writerLoop, this);

        while (sessionActive_) {
            CommandHeader cmdHeader{};
            asio::read(socket_, asio::buffer(&cmdHeader, sizeof(CommandHeader)));

            std::vector<uint8_t> body(cmdHeader.BodySize);
            if (cmdHeader.BodySize > 0) {
                asio::read(socket_, asio::buffer(body.data(), body.size()));
            }

            handleCommand(cmdHeader.CommandType, body);
        }
    } catch (const std::exception& e) {
        Logger::info("Network", std::string("Client disconnected (") + e.what() + ")");
    }

    clientStreaming_ = false;
    stopWriter();
    manager_.unregisterClient(this);
}

void SpyServerSession::enqueueMessage(uint32_t messageType, uint32_t streamType, const void* body, uint32_t bodySize, bool droppable) {
    if (!sessionActive_) return;

    std::lock_guard<std::mutex> lock(txMutex_);

    if (droppable && txQueue_.size() >= MAX_TX_QUEUE_PACKETS) {
        // Drop oldest stream frame for this slow client without stalling USB/DSP or other clients
        return;
    }

    uint32_t seq = 0;
    if (streamType == SPYSERVER_STREAM_TYPE_IQ) seq = iqSequenceNumber_++;
    else if (streamType == SPYSERVER_STREAM_TYPE_FFT) seq = fftSequenceNumber_++;
    else seq = statusSequenceNumber_++;

    MessageHeader header{};
    header.ProtocolID = SPYSERVER_PROTOCOL_VERSION;
    header.MessageType = messageType;
    header.StreamType = streamType;
    header.SequenceNumber = seq;
    header.BodySize = bodySize;

    std::vector<uint8_t> packet(sizeof(MessageHeader) + bodySize);
    std::memcpy(packet.data(), &header, sizeof(MessageHeader));
    if (body && bodySize > 0) {
        std::memcpy(packet.data() + sizeof(MessageHeader), body, bodySize);
    }

    txQueue_.push_back(std::move(packet));
    txCv_.notify_one();
}

void SpyServerSession::sendDeviceInfo() {
    auto& sdr = manager_.getSDR();
    DeviceInfo info{};

    std::string hwKey = sdr.getHardwareKey();
    if (hwKey.find("Airspy") != std::string::npos || hwKey.find("airspy") != std::string::npos) {
        info.DeviceType = SPYSERVER_DEVICE_AIRSPY_ONE;
    } else if (hwKey.find("RTLSDR") != std::string::npos || hwKey.find("rtlsdr") != std::string::npos) {
        info.DeviceType = SPYSERVER_DEVICE_RTLSDR;
    } else {
        info.DeviceType = SPYSERVER_DEVICE_AIRSPY_ONE;
    }

    info.DeviceSerial = sdr.getDeviceSerial();
    info.MaximumSampleRate = static_cast<uint32_t>(sdr.getSampleRate());
    info.MaximumBandwidth = static_cast<uint32_t>(sdr.getSampleRate());
    info.DecimationStageCount = 10;
    info.GainStageCount = 1;
    info.MaximumGainIndex = static_cast<uint32_t>(sdr.getMaxGain());
    info.MinimumFrequency = static_cast<uint32_t>(sdr.getMinFrequency());
    info.MaximumFrequency = static_cast<uint32_t>(sdr.getMaxFrequency());
    info.Resolution = sdr.getADCResolution();
    info.MinimumIQDecimation = 0;
    info.ForcedIQFormat = SPYSERVER_STREAM_FORMAT_INVALID;

    enqueueMessage(SPYSERVER_MSG_TYPE_DEVICE_INFO, SPYSERVER_STREAM_TYPE_STATUS, &info, sizeof(DeviceInfo), false);
}

void SpyServerSession::sendClientSync() {
    if (!sessionActive_) return;

    auto& sdr = manager_.getSDR();
    bool canControl = manager_.hasControl(this);

    double center = sdr.getFrequency();
    double halfBw = sdr.getSampleRate() / 2.0;

    double minTune = canControl ? sdr.getMinFrequency() : std::max(sdr.getMinFrequency(), center - halfBw);
    double maxTune = canControl ? sdr.getMaxFrequency() : std::min(sdr.getMaxFrequency(), center + halfBw);

    double vfo = iqCenterFreq_.load();
    if (vfo < minTune || vfo > maxTune) {
        vfo = center;
        iqCenterFreq_ = vfo;
    }
    updateDecimator();

    ClientSync sync{};
    sync.CanControl = canControl ? 1 : 0;
    sync.Gain = sdr.getCurrentGain();
    sync.DeviceCenterFrequency = static_cast<uint32_t>(center);
    sync.IQCenterFrequency = static_cast<uint32_t>(vfo);
    sync.FFTCenterFrequency = static_cast<uint32_t>(center);
    sync.MinimumIQCenterFrequency = static_cast<uint32_t>(minTune);
    sync.MaximumIQCenterFrequency = static_cast<uint32_t>(maxTune);
    sync.MinimumFFTCenterFrequency = static_cast<uint32_t>(minTune);
    sync.MaximumFFTCenterFrequency = static_cast<uint32_t>(maxTune);

    enqueueMessage(SPYSERVER_MSG_TYPE_CLIENT_SYNC, SPYSERVER_STREAM_TYPE_STATUS, &sync, sizeof(ClientSync), false);
}

void SpyServerSession::updateDecimator() {
    auto& sdr = manager_.getSDR();
    double hwCenter = sdr.getFrequency();
    double hwRate = sdr.getSampleRate();
    uint32_t stage = decimationStage_.load();

    double offsetHz = (stage > 0) ? (iqCenterFreq_.load() - hwCenter) : 0.0;
    decimator_.configure(stage, offsetHz, hwRate);
}

void SpyServerSession::handleCommand(uint32_t commandType, const std::vector<uint8_t>& body) {
    if (commandType == SPYSERVER_CMD_HELLO) {
        if (body.size() >= sizeof(uint32_t)) {
            uint32_t clientProto = 0;
            std::memcpy(&clientProto, body.data(), sizeof(uint32_t));
            std::string clientName(reinterpret_cast<const char*>(body.data() + sizeof(uint32_t)),
                                   body.size() - sizeof(uint32_t));
            Logger::info("Protocol", "Handshake from client: '" + clientName + "' (Protocol v" + std::to_string(clientProto) + ")");
        }
        sendDeviceInfo();
        sendClientSync();
    } else if (commandType == SPYSERVER_CMD_PING) {
        enqueueMessage(SPYSERVER_MSG_TYPE_PONG, SPYSERVER_STREAM_TYPE_STATUS,
                       body.empty() ? nullptr : body.data(),
                       static_cast<uint32_t>(body.size()), false);
    } else if (commandType == SPYSERVER_CMD_SET_SETTING) {
        if (body.size() < 2 * sizeof(uint32_t)) return;

        uint32_t setting = 0;
        uint32_t value = 0;
        std::memcpy(&setting, body.data(), sizeof(uint32_t));
        std::memcpy(&value, body.data() + sizeof(uint32_t), sizeof(uint32_t));

        auto& sdr = manager_.getSDR();

        switch (setting) {
            case SPYSERVER_SETTING_STREAMING_MODE:
                streamingMode_ = value;
                Logger::info("Protocol", "Client requested Streaming Mode: " + std::to_string(value));
                break;

            case SPYSERVER_SETTING_STREAMING_ENABLED:
                clientStreaming_ = (value != 0);
                manager_.updateStreamingState();
                break;

            case SPYSERVER_SETTING_GAIN:
                if (manager_.hasControl(this)) {
                    sdr.setGain(static_cast<double>(value));
                    manager_.broadcastSync();
                }
                break;

            case SPYSERVER_SETTING_IQ_FORMAT:
                iqFormat_ = value;
                Logger::info("Protocol", "Client requested IQ Format: " + std::to_string(value));
                break;

            case SPYSERVER_SETTING_IQ_FREQUENCY: {
                double reqFreq = static_cast<double>(value);
                double hwCenter = sdr.getFrequency();
                double hwRate = sdr.getSampleRate();
                double halfBw = hwRate / 2.0;
                uint32_t stage = decimationStage_.load();

                double decimatedBw = hwRate / std::pow(2.0, stage);
                double maxOffset = std::max(0.0, halfBw - (decimatedBw * 0.45));

                if (stage > 0 && std::abs(reqFreq - hwCenter) <= maxOffset) {
                    iqCenterFreq_ = reqFreq;
                    updateDecimator();
                    sendClientSync();
                } else if (manager_.hasControl(this)) {
                    sdr.setFrequency(reqFreq);
                    iqCenterFreq_ = sdr.getFrequency();
                    updateDecimator();
                    manager_.broadcastSync();
                } else {
                    sendClientSync();
                }
                break;
            }

            case SPYSERVER_SETTING_IQ_DECIMATION:
                decimationStage_ = value;
                Logger::info("Protocol", "Client requested Decimation Stage: " + std::to_string(value));
                updateDecimator();
                sendClientSync();
                break;

            case SPYSERVER_SETTING_IQ_DIGITAL_GAIN: {
                float db = static_cast<float>(static_cast<int32_t>(value));
                digitalGainFactor_ = std::pow(10.0f, db / 20.0f);
                break;
            }

            case SPYSERVER_SETTING_FFT_FREQUENCY:
                if (manager_.hasControl(this)) {
                    double reqFreq = static_cast<double>(value);
                    if (std::abs(reqFreq - sdr.getFrequency()) > 1.0) {
                        sdr.setFrequency(reqFreq);
                        iqCenterFreq_ = sdr.getFrequency();
                        updateDecimator();
                        manager_.broadcastSync();
                    }
                }
                break;

            case SPYSERVER_SETTING_FFT_DB_OFFSET:
                manager_.setFFTOffset(static_cast<float>(static_cast<int32_t>(value)));
                break;

            case SPYSERVER_SETTING_FFT_DB_RANGE:
                manager_.setFFTRange(static_cast<float>(static_cast<int32_t>(value)));
                break;

            case SPYSERVER_SETTING_FFT_DISPLAY_PIXELS:
                Logger::info("Protocol", "Client requested FFT pixels: " + std::to_string(value));
                manager_.setFFTSize(value);
                sendClientSync();
                break;

            default:
                break;
        }
    }
}

void SpyServerSession::pushFFTData(const std::vector<uint8_t>& fftBins) {
    if (!clientStreaming_ || !sessionActive_) return;
    if ((streamingMode_.load() & SPYSERVER_STREAM_TYPE_FFT) == 0) return;

    enqueueMessage(SPYSERVER_MSG_TYPE_UINT8_FFT, SPYSERVER_STREAM_TYPE_FFT,
                   fftBins.data(), static_cast<uint32_t>(fftBins.size()), true);
}

void SpyServerSession::pushIQData(const std::complex<float>* data, size_t numSamples) {
    if (!clientStreaming_ || !sessionActive_) return;
    if ((streamingMode_.load() & SPYSERVER_STREAM_TYPE_IQ) == 0) return;

    decimator_.process(data, numSamples, decimatedBuffer_);
    if (decimatedBuffer_.empty()) return;

    uint16_t appliedGainDb = 0;
    uint32_t msgType = iqConverter_.convert(decimatedBuffer_.data(), decimatedBuffer_.size(),
                                            iqFormat_.load(),
                                            digitalGainFactor_.load(),
                                            manager_.getSDR().getADCResolution(),
                                            iqOutBuffer_, appliedGainDb);

    uint32_t headerMsgType = msgType | (static_cast<uint32_t>(appliedGainDb) << 16);
    enqueueMessage(headerMsgType, SPYSERVER_STREAM_TYPE_IQ,
                   iqOutBuffer_.data(), static_cast<uint32_t>(iqOutBuffer_.size()), true);
}
