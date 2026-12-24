/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */
#include "lotus-kb-sender.h"

#include "lotus-log.h"

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <utility>

KbSender::KbSender(std::string socketPath) : socketPath_(std::move(socketPath)) {}

KbSender::~KbSender() {
    close();
}

bool KbSender::connected() const {
    std::scoped_lock lock(mutex_);
    return fd_.isValid();
}

bool KbSender::writable() const {
    std::scoped_lock lock(mutex_);
    if (!fd_.isValid()) {
        return false;
    }
    pollfd socket{.fd = fd_.get(), .events = POLLOUT, .revents = 0};
    return poll(&socket, 1, 0) == 1 && socket.revents == POLLOUT;
}

bool KbSender::probe() {
    std::scoped_lock lock(mutex_);
    if (fd_.isValid()) {
        pollfd socket{.fd = fd_.get(), .events = POLLOUT, .revents = 0};
        if (poll(&socket, 1, 0) != 1) {
            return false;
        }
        if ((socket.revents & (POLLHUP | POLLERR | POLLNVAL)) == 0) {
            return (socket.revents & POLLOUT) != 0;
        }
        // Expose the loss to Auto for one observation even when the peer
        // restarted quickly. Reconnect on the next idle probe.
        fd_.reset();
        return false;
    }
    return connectLocked(false);
}

bool KbSender::ensureConnected() {
    std::scoped_lock lock(mutex_);
    if (fd_.isValid()) {
        return true;
    }
    return connectLocked();
}

bool KbSender::send(const KbMsg& msg) {
    return submit(msg) == fcitx::DeliveryResult::Pending;
}

fcitx::DeliveryResult KbSender::submit(const KbMsg& msg) {
    using fcitx::DeliveryResult;
    std::scoped_lock lock(mutex_);
    // A Cancel belongs to the old connection. Never reconnect to cancel a
    // different client's request. SOCK_SEQPACKET rejects whole records.
    const bool cancel = msg.op == KbOp::Cancel;
    int        error  = 0;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!fd_.isValid()) {
            if (cancel) {
                return DeliveryResult::Rejected;
            }
            if (!connectLocked()) {
                LOTUS_ERROR("Cannot send key request since cannot connect to uinput server");
                return DeliveryResult::Rejected;
            }
        }
        const ssize_t written = ::send(fd_.get(), &msg, sizeof(msg), MSG_NOSIGNAL | MSG_DONTWAIT);
        if (std::cmp_equal(written, sizeof(msg))) {
            return DeliveryResult::Pending;
        }
        error = errno;
        fd_.reset();
        if (written >= 0) {
            LOTUS_WARN("Incomplete keyboard packet, refusing to retry");
            return DeliveryResult::Uncertain;
        }
        if (cancel || (error != EPIPE && error != ECONNRESET && error != ENOTCONN)) {
            break;
        }
    }
    LOTUS_WARN("Failed to send key request: " + std::string(std::strerror(error)));
    return DeliveryResult::Rejected;
}

void KbSender::close() {
    std::scoped_lock lock(mutex_);
    fd_.reset();
}

bool KbSender::connectLocked(bool reportErrors) {
    sockaddr_un address{};
    address.sun_family     = AF_UNIX;
    address.sun_path[0]    = '\0';
    const auto& socketPath = socketPath_;
    if (socketPath.size() >= sizeof(address.sun_path)) {
        return false;
    }
    std::memcpy(&address.sun_path[1], socketPath.data(), socketPath.size());
    const auto length = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + socketPath.size() + 1);

    FdGuard    candidate(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
    if (!candidate.isValid()) {
        LOTUS_ERROR("Failed to create keyboard socket: " + std::string(std::strerror(errno)));
        return false;
    }
    if (connect(candidate.get(), reinterpret_cast<const sockaddr*>(&address), length) != 0) {
        if (reportErrors) {
            LOTUS_ERROR("Failed to connect to socket: " + std::string(std::strerror(errno)));
        }
        return false;
    }
    fd_ = std::move(candidate);
    return true;
}
