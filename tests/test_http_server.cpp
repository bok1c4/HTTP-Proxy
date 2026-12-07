// Unit tests for HttpServer::choosePage: which page and status a request
// line gets.
#include "../headers/http_server.h"
#include "check.h"

static void expect(const std::string &request, int status,
                   const std::string &file) {
  PageChoice page = HttpServer::choosePage(request);
  CHECK(page.status == status);
  CHECK(page.file == file);
  if (page.status != status || page.file != file) {
    std::cerr << "  request: " << request.substr(0, request.find("\r\n"))
              << " -> " << page.status << " " << page.file << std::endl;
  }
}

int main() {
  // Routes.
  expect("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n", 200, "index.html");
  expect("GET /about HTTP/1.1\r\n\r\n", 200, "about.html");
  expect("GET /contact HTTP/1.1\r\n\r\n", 200, "contact.html");

  // Anything else is a real 404, not a 200 with the 404 page.
  expect("GET /missing HTTP/1.1\r\n\r\n", 404, "404.html");
  expect("GET /about/ HTTP/1.1\r\n\r\n", 404, "404.html");

  // Only the request line counts: "GET " in a header or body is ignored.
  expect("POST /about HTTP/1.1\r\nX-Note: GET /contact \r\n\r\n", 405, "");
  expect("HEAD / HTTP/1.1\r\n\r\n", 405, "");

  // A request line without a version still finds its target.
  expect("GET /about", 200, "about.html");
  expect("", 405, "");

  TEST_MAIN_END();
}
