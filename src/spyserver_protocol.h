#pragma once

#include <cstdint>

#define SPYSERVER_PROTOCOL_VERSION (((2) << 24) | ((0) << 16) | (1921))

enum SpyServerDeviceType : uint32_t {
    SPYSERVER_DEVICE_INVALID    = 0,
    SPYSERVER_DEVICE_AIRSPY_ONE = 1,
    SPYSERVER_DEVICE_AIRSPY_HF  = 2,
    SPYSERVER_DEVICE_RTLSDR     = 3
};

enum SpyServerCommandType : uint32_t {
    SPYSERVER_CMD_HELLO       = 0,
    SPYSERVER_CMD_GET_SETTING = 1,
    SPYSERVER_CMD_SET_SETTING = 2,
    SPYSERVER_CMD_PING        = 3
};

enum SpyServerSettingType : uint32_t {
    SPYSERVER_SETTING_STREAMING_MODE     = 0,
    SPYSERVER_SETTING_STREAMING_ENABLED  = 1,
    SPYSERVER_SETTING_GAIN               = 2,
    SPYSERVER_SETTING_IQ_FORMAT          = 100,
    SPYSERVER_SETTING_IQ_FREQUENCY       = 101,
    SPYSERVER_SETTING_IQ_DECIMATION      = 102,
    SPYSERVER_SETTING_IQ_DIGITAL_GAIN    = 103,
    SPYSERVER_SETTING_FFT_FORMAT         = 200,
    SPYSERVER_SETTING_FFT_FREQUENCY      = 201,
    SPYSERVER_SETTING_FFT_DECIMATION     = 202,
    SPYSERVER_SETTING_FFT_DB_OFFSET      = 203,
    SPYSERVER_SETTING_FFT_DB_RANGE       = 204,
    SPYSERVER_SETTING_FFT_DISPLAY_PIXELS = 205
};

enum SpyServerStreamType : uint32_t {
    SPYSERVER_STREAM_TYPE_STATUS = 0,
    SPYSERVER_STREAM_TYPE_IQ     = 1,
    SPYSERVER_STREAM_TYPE_AF     = 2,
    SPYSERVER_STREAM_TYPE_FFT    = 4
};

enum SpyServerStreamingMode : uint32_t {
    SPYSERVER_STREAM_MODE_IQ_ONLY  = 1,
    SPYSERVER_STREAM_MODE_AF_ONLY  = 2,
    SPYSERVER_STREAM_MODE_FFT_ONLY = 4,
    SPYSERVER_STREAM_MODE_FFT_IQ   = 5,
    SPYSERVER_STREAM_MODE_FFT_AF   = 6
};

enum SpyServerStreamFormat : uint32_t {
    SPYSERVER_STREAM_FORMAT_INVALID = 0,
    SPYSERVER_STREAM_FORMAT_UINT8   = 1,
    SPYSERVER_STREAM_FORMAT_INT16   = 2,
    SPYSERVER_STREAM_FORMAT_INT24   = 3,
    SPYSERVER_STREAM_FORMAT_FLOAT   = 4,
    SPYSERVER_STREAM_FORMAT_DINT4   = 5
};

enum SpyServerMessageType : uint32_t {
    SPYSERVER_MSG_TYPE_DEVICE_INFO  = 0,
    SPYSERVER_MSG_TYPE_CLIENT_SYNC  = 1,
    SPYSERVER_MSG_TYPE_PONG         = 2,
    SPYSERVER_MSG_TYPE_READ_SETTING = 3,
    SPYSERVER_MSG_TYPE_UINT8_IQ     = 100,
    SPYSERVER_MSG_TYPE_INT16_IQ     = 101,
    SPYSERVER_MSG_TYPE_INT24_IQ     = 102,
    SPYSERVER_MSG_TYPE_FLOAT_IQ     = 103,
    SPYSERVER_MSG_TYPE_DINT4_IQ     = 104,
    SPYSERVER_MSG_TYPE_UINT8_AF     = 200,
    SPYSERVER_MSG_TYPE_INT16_AF     = 201,
    SPYSERVER_MSG_TYPE_INT24_AF     = 202,
    SPYSERVER_MSG_TYPE_FLOAT_AF     = 203,
    SPYSERVER_MSG_TYPE_DINT4_FFT    = 300,
    SPYSERVER_MSG_TYPE_UINT8_FFT    = 301
};

#pragma pack(push, 1)

struct CommandHeader {
    uint32_t CommandType;
    uint32_t BodySize;
};

struct MessageHeader {
    uint32_t ProtocolID;
    uint32_t MessageType;
    uint32_t StreamType;
    uint32_t SequenceNumber;
    uint32_t BodySize;
};

struct DeviceInfo {
    uint32_t DeviceType;
    uint32_t DeviceSerial;
    uint32_t MaximumSampleRate;
    uint32_t MaximumBandwidth;
    uint32_t DecimationStageCount;
    uint32_t GainStageCount;
    uint32_t MaximumGainIndex;
    uint32_t MinimumFrequency;
    uint32_t MaximumFrequency;
    uint32_t Resolution;
    uint32_t MinimumIQDecimation;
    uint32_t ForcedIQFormat;
};

struct ClientSync {
    uint32_t CanControl;
    uint32_t Gain;
    uint32_t DeviceCenterFrequency;
    uint32_t IQCenterFrequency;
    uint32_t FFTCenterFrequency;
    uint32_t MinimumIQCenterFrequency;
    uint32_t MaximumIQCenterFrequency;
    uint32_t MinimumFFTCenterFrequency;
    uint32_t MaximumFFTCenterFrequency;
};

#pragma pack(pop)
