#include "../headers/relay.h"

#include <cerrno>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>

// Sends all of buf. MSG_NOSIGNAL: a peer that hung up gives EPIPE here
// instead of a SIGPIPE that would end the whole process.
static bool sendAll(int fd, const char *buf, ssize_t len) {
  while (len > 0) {
    ssize_t sent = send(fd, buf, len, MSG_NOSIGNAL);
    if (sent < 0) {
      if (errno == EINTR)
        continue;
      return false;
    }
    buf += sent;
    len -= sent;
  }
  return true;
}

void relay(int clientSide, int serverSide) {
  // [0]: client -> server, [1]: server -> client
  const int from[2] = {clientSide, serverSide};
  const int to[2] = {serverSide, clientSide};
  bool open[2] = {true, true};
  char buffer[4096];

  while (open[0] || open[1]) {
    pollfd fds[2];
    int n = 0;
    int dir[2];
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

    for (int i = 0; i < n; ++i) {
      if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR)))
        continue;
      int d = dir[i];
      ssize_t got = recv(from[d], buffer, sizeof(buffer), 0);
      if (got < 0 && errno == EINTR)
        continue;
      if (got <= 0) {
        // This direction is finished: pass the EOF on.
        open[d] = false;
        shutdown(to[d], SHUT_WR);
        if (got < 0)
          return;
        continue;
      }
      if (!sendAll(to[d], buffer, got))
        return;
    }
  }
}
