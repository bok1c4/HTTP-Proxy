#ifndef ONION_H
#define ONION_H

// Layered encryption between proxy hops.
//
// Every hop after the first has two AES-256-GCM keys, one for each
// direction. The first hop (the entry) knows the keys of every later hop.
// Toward the server, the entry seals each piece of the client's request
// once per later hop, innermost layer for the last hop; each later hop
// opens one layer, and the last hop (the exit) sends the plaintext to the
// HTTP server. Toward the client, every later hop seals what it receives
// with its own key and the entry opens all the layers.
//
// On the wire between hops, each message is a frame: a 4-byte big-endian
// length, then the sealed bytes (12-byte random nonce, ciphertext,
// 16-byte tag).

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace onion {

constexpr size_t KEY_BYTES = 32;   // AES-256
constexpr size_t NONCE_BYTES = 12; // GCM's standard nonce
constexpr size_t TAG_BYTES = 16;
constexpr size_t OVERHEAD = NONCE_BYTES + TAG_BYTES;

// Largest frame a hop accepts. A hop reads at most 4096 bytes at a time
// and five hops add 5 * OVERHEAD, so real frames stay far below this.
constexpr uint32_t MAX_FRAME = 64 * 1024;

using Key = std::array<unsigned char, KEY_BYTES>;

struct HopKeys {
  Key forward;  // client -> server
  Key backward; // server -> client
};

// Two fresh random keys from OpenSSL's RAND_bytes. Throws
// std::runtime_error if the generator fails.
HopKeys generateHopKeys();

// nonce || ciphertext || tag. Throws std::runtime_error on an OpenSSL
// failure.
std::string seal(const Key &key, const std::string &plaintext);

// Opens what seal() produced. Returns nothing if the input is too short,
// was sealed with another key, or was changed on the way.
std::optional<std::string> open(const Key &key, const std::string &sealed);

// 4-byte big-endian length, then the payload.
std::string frame(const std::string &payload);

// Collects bytes from a stream and hands out whole frames.
class FrameReader {
public:
  void append(const char *data, size_t len);

  // The next complete frame's payload, or nothing if more bytes are
  // needed. Sets bad() and returns nothing if a length exceeds MAX_FRAME.
  std::optional<std::string> next();

  bool bad() const { return bad_; }

  // True if bytes of an unfinished frame are waiting.
  bool pending() const { return !buffer_.empty(); }

private:
  std::string buffer_;
  bool bad_ = false;
};

// What one hop does to the bytes that pass through it.
struct Layers {
  // Traffic with the previous hop is framed (every hop but the entry).
  bool framedClientSide = false;
  // Traffic with the next hop is framed (every hop but the exit).
  bool framedServerSide = false;
  // This hop's own keys: set on every hop but the entry.
  std::optional<HopKeys> own;
  // Entry only: the keys of hops 2..N, in path order.
  std::vector<HopKeys> path;
};

// The Layers of hop `index` (0-based) in a chain of `keys.size()` hops.
// keys[0] is unused: the entry has no layer of its own. With one hop,
// nothing is encrypted.
Layers layersForHop(size_t index, const std::vector<HopKeys> &keys);

} // namespace onion

#endif
