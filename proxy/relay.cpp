#include "../headers/relay.h"

#include <cerrno>
#include <iostream>
#include <optional>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>

namespace {

// Sends all of buf. MSG_NOSIGNAL: a peer that hung up gives EPIPE here
// instead of a SIGPIPE that would end the whole process.
bool sendAll(int fd, const char *buf, size_t len) {
  while (len > 0) {
    ssize_t sent = send(fd, buf, len, MSG_NOSIGNAL);
    if (sent < 0) {
      if (errno == EINTR)
        continue;
      return false;
    }
    buf += sent;
    len -= static_cast<size_t>(sent);
  }
  return true;
}

enum Direction { TOWARD_SERVER = 0, TOWARD_CLIENT = 1 };

// Applies this hop's layers to one message. Returns nothing if a layer
// does not open.
std::optional<std::string> transform(Direction d, std::string data,
                                     const onion::Layers &layers) {
  if (d == TOWARD_SERVER) {
    if (layers.framedClientSide) {
      auto opened = onion::open(layers.own->forward, data);
      if (!opened)
        return std::nullopt;
      data = std::move(*opened);
    }
    // Entry: innermost layer for the last hop, outermost for hop 2.
    for (auto it = layers.path.rbegin(); it != layers.path.rend(); ++it)
      data = onion::seal(it->forward, data);
  } else {
    if (layers.own)
      data = onion::seal(layers.own->backward, data);
    // Entry: hop 2 sealed last, so its layer comes off first.
    for (const auto &hop : layers.path) {
      auto opened = onion::open(hop.backward, data);
      if (!opened)
        return std::nullopt;
      data = std::move(*opened);
    }
  }
  return data;
}

} // namespace

void relay(int clientSide, int serverSide, const onion::Layers &layers) {
  const int from[2] = {clientSide, serverSide};
  const int to[2] = {serverSide, clientSide};
  const bool framedIn[2] = {layers.framedClientSide, layers.framedServerSide};
  const bool framedOut[2] = {layers.framedServerSide,
                             layers.framedClientSide};
  onion::FrameReader readers[2];
  bool open[2] = {true, true};
  char buffer[4096];

  // A framed side carries a frame per message; a plain side carries the
  // bytes as they arrive.
  auto forward = [&](int d, std::string message) {
    auto out = transform(static_cast<Direction>(d), std::move(message), layers);
    if (!out) {
      std::cerr << "[Proxy] A layer did not open: wrong key or changed bytes"
                << std::endl;
      return false;
    }
    const std::string wire = framedOut[d] ? onion::frame(*out) : *out;
    return sendAll(to[d], wire.data(), wire.size());
  };

  while (open[0] || open[1]) {
    pollfd fds[2];
    int dir[2];
    nfds_t n = 0;
    for (int d = 0; d < 2; ++d) {
      if (open[d]) {
        fds[n] = {from[d], POLLIN, 0};
        dir[n] = d;
        ++n;
      }
    }

    if (poll(fds, n, -1) < 0) {
      if (errno == EINTR)
        continue;
      return;
    }

    for (nfds_t i = 0; i < n; ++i) {
      if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR)))
        continue;
      const int d = dir[i];
      ssize_t got = recv(from[d], buffer, sizeof(buffer), 0);
      if (got < 0 && errno == EINTR)
        continue;
      if (got <= 0) {
        // This direction is finished: pass the EOF on. A frame cut off
        // by the EOF is dropped.
        if (readers[d].pending())
          std::cerr << "[Proxy] Connection ended inside a frame" << std::endl;
        open[d] = false;
        shutdown(to[d], SHUT_WR);
        if (got < 0)
          return;
        continue;
      }

      if (!framedIn[d]) {
        if (!forward(d, std::string(buffer, static_cast<size_t>(got))))
          return;
        continue;
      }

      readers[d].append(buffer, static_cast<size_t>(got));
      while (auto payload = readers[d].next()) {
        if (!forward(d, std::move(*payload)))
          return;
      }
      if (readers[d].bad()) {
        std::cerr << "[Proxy] Frame larger than " << onion::MAX_FRAME
                  << " bytes" << std::endl;
        return;
      }
    }
  }
}
