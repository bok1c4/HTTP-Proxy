// Unit tests for the layered encryption in onion.h.
#include "../headers/onion.h"
#include "check.h"

#include <string>
#include <vector>

using namespace onion;

static void sealAndOpen() {
  const HopKeys k = generateHopKeys();
  const std::string msg = "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n";

  std::string sealed = seal(k.forward, msg);
  CHECK(sealed.size() == msg.size() + OVERHEAD);
  CHECK(sealed.find("GET") == std::string::npos);

  auto opened = open(k.forward, sealed);
  CHECK(opened && *opened == msg);

  // The same message sealed twice looks different (fresh nonce).
  CHECK(seal(k.forward, msg) != sealed);

  // Empty messages work too.
  auto empty = open(k.forward, seal(k.forward, ""));
  CHECK(empty && empty->empty());
}

static void rejectsChangedOrForeignBytes() {
  const HopKeys k = generateHopKeys();
  const HopKeys other = generateHopKeys();
  const std::string sealed = seal(k.forward, "hello");

  // Wrong key, or the other direction's key.
  CHECK(!open(other.forward, sealed));
  CHECK(!open(k.backward, sealed));

  // Any changed byte: nonce, ciphertext or tag.
  for (size_t i = 0; i < sealed.size(); ++i) {
    std::string bad = sealed;
    bad[i] ^= 0x01;
    CHECK(!open(k.forward, bad));
  }

  // Too short to hold a nonce and a tag.
  CHECK(!open(k.forward, sealed.substr(0, OVERHEAD - 1)));
}

static void frames() {
  FrameReader r;
  const std::string a = frame("first");
  const std::string b = frame(std::string(5000, 'x'));
  const std::string c = frame("");

  // Two and a half frames in one read, then the rest byte by byte.
  std::string stream = a + b + c;
  size_t cut = a.size() + b.size() / 2;
  r.append(stream.data(), cut);
  auto f1 = r.next();
  CHECK(f1 && *f1 == "first");
  CHECK(!r.next());
  CHECK(r.pending());
  for (size_t i = cut; i < stream.size(); ++i)
    r.append(&stream[i], 1);
  auto f2 = r.next();
  CHECK(f2 && *f2 == std::string(5000, 'x'));
  auto f3 = r.next();
  CHECK(f3 && f3->empty());
  CHECK(!r.next());
  CHECK(!r.pending());
  CHECK(!r.bad());

  // A length above MAX_FRAME is refused before anything is buffered for it.
  FrameReader big;
  const char header[4] = {0x7f, 0, 0, 0};
  big.append(header, 4);
  CHECK(!big.next());
  CHECK(big.bad());
}

static void layersPerHop() {
  std::vector<HopKeys> keys;
  for (int i = 0; i < 3; ++i)
    keys.push_back(generateHopKeys());

  // One hop: nothing to do.
  std::vector<HopKeys> one(keys.begin(), keys.begin() + 1);
  Layers solo = layersForHop(0, one);
  CHECK(!solo.framedClientSide && !solo.framedServerSide);
  CHECK(!solo.own && solo.path.empty());

  // Three hops: entry, middle, exit.
  Layers entry = layersForHop(0, keys);
  CHECK(!entry.framedClientSide && entry.framedServerSide);
  CHECK(!entry.own && entry.path.size() == 2);
  CHECK(entry.path[0].forward == keys[1].forward);
  CHECK(entry.path[1].forward == keys[2].forward);

  Layers middle = layersForHop(1, keys);
  CHECK(middle.framedClientSide && middle.framedServerSide);
  CHECK(middle.own && middle.own->forward == keys[1].forward);
  CHECK(middle.path.empty());

  Layers exit = layersForHop(2, keys);
  CHECK(exit.framedClientSide && !exit.framedServerSide);
  CHECK(exit.own && exit.own->forward == keys[2].forward);
}

static void layersPeelInPathOrder() {
  const HopKeys hop2 = generateHopKeys(), hop3 = generateHopKeys();
  const std::string msg = "secret request";

  // What the entry does: innermost layer for the last hop.
  std::string onionMsg = seal(hop2.forward, seal(hop3.forward, msg));
  CHECK(onionMsg.size() == msg.size() + 2 * OVERHEAD);

  // Hop 3 cannot open it first; hop 2 must.
  CHECK(!open(hop3.forward, onionMsg));
  auto afterHop2 = open(hop2.forward, onionMsg);
  CHECK(afterHop2);
  CHECK(afterHop2 && afterHop2->find("secret") == std::string::npos);
  auto afterHop3 = afterHop2 ? open(hop3.forward, *afterHop2) : std::nullopt;
  CHECK(afterHop3 && *afterHop3 == msg);
}

int main() {
  sealAndOpen();
  rejectsChangedOrForeignBytes();
  frames();
  layersPerHop();
  layersPeelInPathOrder();
  TEST_MAIN_END();
}
