#include "./headers/http_server.h"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <netinet/in.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

static const char *const CONTENT_DIR = "content/";

PageChoice HttpServer::choosePage(const std::string &request) {
  // The request line is "METHOD SP TARGET SP VERSION".
  std::string line = request.substr(0, request.find("\r\n"));
  size_t methodEnd = line.find(' ');
  std::string method = line.substr(0, methodEnd);

  if (method != "GET") {
    return {405, "Method Not Allowed", ""};
  }

  std::string target = "/";
  if (methodEnd != std::string::npos) {
    size_t start = methodEnd + 1;
    size_t end = line.find(' ', start);
    target = line.substr(start, end == std::string::npos ? std::string::npos
                                                         : end - start);
  }

  if (target == "/") {
    return {200, "OK", "index.html"};
  } else if (target == "/about") {
    return {200, "OK", "about.html"};
  } else if (target == "/contact") {
    return {200, "OK", "contact.html"};
  }
  return {404, "Not Found", "404.html"};
}

void HttpServer::runServer(int serverSocket) {
  if (serverSocket == -1) {
    std::cerr << "Invalid HTTP socket file descriptor!" << std::endl;
    throw std::runtime_error("Invalid HTTP socket fd for listening");
  }

  std::cout << "HTTP Server is running and listening on port..." << std::endl;

  while (true) {
    sockaddr_in client_address;
    socklen_t client_len = sizeof(client_address);

    int client_socket =
        accept(serverSocket, (struct sockaddr *)&client_address, &client_len);
    if (client_socket == -1) {
      std::cerr << "HTTP Server: Failed to accept proxy connection"
                << std::endl;
      continue;
    }

    std::cout << "HTTP Server: Proxy connected!" << std::endl;

    char requestBuffer[4096];
    int bytesRead =
        recv(client_socket, requestBuffer, sizeof(requestBuffer) - 1, 0);

    if (bytesRead < 0) {
      std::cerr << "HTTP Server: Failed to read proxy request" << std::endl;
      close(client_socket);
      continue;
    }

    requestBuffer[bytesRead] = '\0';

    PageChoice page = choosePage(std::string(requestBuffer));

    // Pages are read from content/ under the directory the program is
    // started from: run it from the repository root. A 405 has no body.
    std::string htmlContent;
    if (!page.file.empty()) {
      std::string pagePath = std::string(CONTENT_DIR) + page.file;
      std::ifstream htmlFile(pagePath);
      if (htmlFile.is_open()) {
        std::ostringstream buffer;
        buffer << htmlFile.rdbuf();
        htmlContent = buffer.str();
      } else {
        std::cerr << "Failed to open " << pagePath << std::endl;
        page = {500, "Internal Server Error", ""};
      }
    }

    // Build the HTTP response with the HTML content
    std::ostringstream response;
    response << "HTTP/1.1 " << page.status << " " << page.reason << "\r\n"
             << "Content-Type: text/html\r\n"
             << "Content-Length: " << htmlContent.size() << "\r\n"
             << (page.status == 405 ? "Allow: GET\r\n" : "")
             << "Connection: close\r\n"
             << "\r\n"
             << htmlContent;

    // Send the HTTP response to the client
    const std::string out = response.str();
    send(client_socket, out.c_str(), out.size(), MSG_NOSIGNAL);

    // Close the client socket
    close(client_socket);
  }
}
