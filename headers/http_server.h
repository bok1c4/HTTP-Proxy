#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <netinet/in.h>
#include <string>
#include <sys/socket.h>

// What the server answers for one request: the status line's code and
// reason, and the page under content/ to send as the body.
struct PageChoice {
  int status;
  std::string reason;
  std::string file;
};

class HttpServer {
public:
  void runServer(int serverSocket);

  // Maps a raw HTTP request to the page to serve. Reads only the request
  // line ("GET /about HTTP/1.1").
  static PageChoice choosePage(const std::string &request);
};

#endif
