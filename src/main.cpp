#include <iostream>
#include <csignal>
#include <asio.hpp>
#include "config.h"
#include "logger.h"
#include "sdr_device.h"
#include "server_manager.h"

using asio::ip::tcp;

int main(int argc, char* argv[]) {
    ServerConfig config;
    if (!config.load(argc, argv)) {
        return 0;
    }

    if (config.listDevicesOnly) {
        SDRDevice::listDevices();
        return 0;
    }

    Logger::info("System", "Starting OpenSpyServer v0.5.0...");

    SDRDevice sdr;
    if (!sdr.open(config)) {
        return 1;
    }

    ServerManager manager(sdr, config.allowControl);

    try {
        asio::io_context io_context;
        tcp::acceptor acceptor(io_context);
        tcp::endpoint endpoint(asio::ip::make_address(config.bindHost), config.bindPort);

        acceptor.open(endpoint.protocol());
        acceptor.set_option(tcp::acceptor::reuse_address(true));
        acceptor.bind(endpoint);
        acceptor.listen();

        // Handle SIGINT (Ctrl+C) and SIGTERM (systemd stop) gracefully
        asio::signal_set signals(io_context, SIGINT, SIGTERM);
        signals.async_wait([&](const asio::error_code&, int signalNumber) {
            Logger::info("System", "Shutdown signal received (" + std::to_string(signalNumber) + "). Stopping server...");
            acceptor.close();
            io_context.stop();
        });

        // Asynchronous accept loop so signals can interrupt cleanly
        std::function<void()> doAccept = [&]() {
            acceptor.async_accept([&](const asio::error_code& ec, tcp::socket socket) {
                if (!ec) {
                    manager.addClient(std::move(socket));
                    doAccept();
                }
            });
        };

        doAccept();

        Logger::info("Network", "Listening on " + config.bindHost + ":" + std::to_string(config.bindPort) +
        " (Multi-client enabled, Control=" + (config.allowControl ? "ON" : "LOCKED") + ")...");

        io_context.run();
    } catch (const std::exception& e) {
        Logger::error("Fatal", std::string("Server error: ") + e.what());
        return 1;
    }

    sdr.close();
    Logger::info("System", "OpenSpyServer stopped cleanly.");
    return 0;
}
