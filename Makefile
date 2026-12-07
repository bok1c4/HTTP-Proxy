# Compiler and flags
CC = clang++
CFLAGS = -Wall -Wextra -g -std=c++17 -I./headers
# OpenSSL's libcrypto for AES-256-GCM (Debian/Ubuntu: libssl-dev)
LDLIBS = -lcrypto -pthread

# Directories
SRC_DIR = .
PROXY_DIR = proxy
BIN_DIR = bin
CONTENT_DIR = content

# Source and object files
SRCS = $(SRC_DIR)/main.cpp \
       $(SRC_DIR)/http_server.cpp \
       $(SRC_DIR)/http_sockets.cpp \
       $(SRC_DIR)/utils.cpp \
       $(PROXY_DIR)/proxy.cpp \
       $(PROXY_DIR)/relay.cpp \
       $(PROXY_DIR)/onion.cpp

OBJS = $(SRCS:.cpp=.o)

# Target binary
TARGET = $(BIN_DIR)/main

# Default rule (build everything)
all: build

# Ensure binary directory exists
$(BIN_DIR):
	mkdir -p $(BIN_DIR)

# Build the project
build: $(TARGET)

# Link object files into the final binary
$(TARGET): $(OBJS) | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

# Compile each .cpp file into a .o file
%.o: %.cpp
	$(CC) $(CFLAGS) -c $< -o $@

# Unit tests: each tests/test_*.cpp is linked with the sources it tests,
# without main.cpp
TEST_BIN_DIR = $(BIN_DIR)/tests

$(TEST_BIN_DIR):
	mkdir -p $(TEST_BIN_DIR)

$(TEST_BIN_DIR)/test_utils: tests/test_utils.cpp tests/check.h $(SRC_DIR)/utils.o | $(TEST_BIN_DIR)
	$(CC) $(CFLAGS) -o $@ tests/test_utils.cpp $(SRC_DIR)/utils.o

$(TEST_BIN_DIR)/test_http_server: tests/test_http_server.cpp tests/check.h $(SRC_DIR)/http_server.o | $(TEST_BIN_DIR)
	$(CC) $(CFLAGS) -o $@ tests/test_http_server.cpp $(SRC_DIR)/http_server.o

$(TEST_BIN_DIR)/test_relay: tests/test_relay.cpp tests/check.h $(PROXY_DIR)/relay.o $(PROXY_DIR)/onion.o | $(TEST_BIN_DIR)
	$(CC) $(CFLAGS) -o $@ tests/test_relay.cpp $(PROXY_DIR)/relay.o $(PROXY_DIR)/onion.o $(LDLIBS)

$(TEST_BIN_DIR)/test_onion: tests/test_onion.cpp tests/check.h $(PROXY_DIR)/onion.o | $(TEST_BIN_DIR)
	$(CC) $(CFLAGS) -o $@ tests/test_onion.cpp $(PROXY_DIR)/onion.o $(LDLIBS)

test: $(TEST_BIN_DIR)/test_utils $(TEST_BIN_DIR)/test_http_server $(TEST_BIN_DIR)/test_relay $(TEST_BIN_DIR)/test_onion
	$(TEST_BIN_DIR)/test_utils
	$(TEST_BIN_DIR)/test_http_server
	$(TEST_BIN_DIR)/test_relay
	$(TEST_BIN_DIR)/test_onion

# End-to-end: the whole chain, with curl. One hop sends plain bytes; with
# more, every link between hops is encrypted.
e2e: build
	tests/e2e.sh 1
	tests/e2e.sh 2
	tests/e2e.sh 5

# Debug build with debug symbols
debug: CFLAGS += -DDEBUG
debug: clean build
	@echo "Debug build complete with debug flags."

# Clean all build artifacts
clean:
	rm -f $(OBJS)
	rm -f $(TARGET)
	rm -rf $(BIN_DIR)

# Phony targets
.PHONY: all build clean debug test e2e

