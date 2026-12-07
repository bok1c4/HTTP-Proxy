#ifndef PROXY_SERVER_H
#define PROXY_SERVER_H

#include "onion.h"
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>

class ProxyServer {
public:
  ProxyServer();
  void Start();

  // setters
  void setPointToIp(std::string httpServerIP);
  void setPointToPort(int httpServerPort);
  void setProxyPort(int port);
  void setSocket(int socket);
  // What this hop encrypts or decrypts (see onion.h). Default: nothing.
  void setLayers(onion::Layers layers);

  // getters
  std::string getPointedToIp();
  int getPointedToPort();
  int getProxyPort();
  int getSocket();

private:
  void HandleConnection(int clientSocket);
  std::string httpServerIP;
  int httpServerPort;
  int proxy_socket;
  int proxy_port;
  onion::Layers layers;
};

#endif
