#include "spyserver_session.h"
#include "server_manager.h"
#include "logger.h"
#include <cmath>
#include <cstring>
#include <algorithm>

SpyServerSession::SpyServerSession(asio::ip::tcp::socket socket, ServerManager& manager)
: socket_(std::move(socket)), manager_(manager) {
    iqCenterFreq_ = manager_.getSDR().getFrequency();
}

SpyServerSession::~SpyServerSession() {
    clientStreaming_ = false;
}

void SpyServerSession::run() {
    if (!manager_.registerClient(this)) {
        return;
    }

    try {
        socket_.set_option(asio::ip::tcp::no_delay(true));
        std::string remoteIp = socket_.remote_endpoint().address().to_string();
        Logger::info("Network", "Client connected from " + remoteIp);

        while (true) {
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
    manager_.unregisterClient(this);
}

void SpyServerSession::sendMessage(uint32_t messageType, uint32_t streamType, const void* body, uint32_t bodySize) {
    std::lock_guard<std::mutex> lock(sendMutex_);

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

    std::vector<asio::const_buffer> buffers;
    buffers.push_back(asio::buffer(&header, sizeof(MessageHeader)));
    if (body && bodySize > 0) {
        buffers.push_back(asio::buffer(body, bodySize));
    }

    asio::write(socket_, buffers);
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

    sendMessage(SPYSERVER_MSG_TYPE_DEVICE_INFO, SPYSERVER_STREAM_TYPE_STATUS, &info, sizeof(DeviceInfo));
}

void SpyServerSession::sendClientSync() {
    try {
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

        sendMessage(SPYSERVER_MSG_TYPE_CLIENT_SYNC, SPYSERVER_STREAM_TYPE_STATUS, &sync, sizeof(ClientSync));
    } catch (...) {}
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
        sendMessage(SPYSERVER_MSG_TYPE_PONG, SPYSERVER_STREAM_TYPE_STATUS,
                    body.empty() ? nullptr : body.data(),
                    static_cast<uint32_t>(body.size()));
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
    if (!clientStreaming_) return;
    if ((streamingMode_.load() & SPYSERVER_STREAM_TYPE_FFT) == 0) return;

    try {
        sendMessage(SPYSERVER_MSG_TYPE_UINT8_FFT, SPYSERVER_STREAM_TYPE_FFT,
                    fftBins.data(), static_cast<uint32_t>(fftBins.size()));
    } catch (...) {
        clientStreaming_ = false;
    }
}

void SpyServerSession::pushIQData(const std::complex<float>* data, size_t numSamples) {
    if (!clientStreaming_) return;
    if ((streamingMode_.load() & SPYSERVER_STREAM_TYPE_IQ) == 0) return;

    try {
        std::vector<std::complex<float>> decimatedSamples;
        decimator_.process(data, numSamples, decimatedSamples);
        if (decimatedSamples.empty()) return;

        std::vector<uint8_t> outBuffer;
        uint16_t appliedGainDb = 0;
        uint32_t msgType = iqConverter_.convert(decimatedSamples.data(), decimatedSamples.size(),
                                                iqFormat_.load(),
                                                digitalGainFactor_.load(),
                                                manager_.getSDR().getADCResolution(),
                                                outBuffer, appliedGainDb);

        uint32_t headerMsgType = msgType | (static_cast<uint32_t>(appliedGainDb) << 16);
        sendMessage(headerMsgType, SPYSERVER_STREAM_TYPE_IQ, outBuffer.data(), static_cast<uint32_t>(outBuffer.size()));
    } catch (...) {
        clientStreaming_ = false;
    }
}
