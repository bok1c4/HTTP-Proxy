#include "../headers/onion.h"

#include <memory>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdexcept>

namespace onion {

namespace {

struct CtxFree {
  void operator()(EVP_CIPHER_CTX *ctx) const { EVP_CIPHER_CTX_free(ctx); }
};
using Ctx = std::unique_ptr<EVP_CIPHER_CTX, CtxFree>;

const unsigned char *bytes(const std::string &s) {
  return reinterpret_cast<const unsigned char *>(s.data());
}

unsigned char *bytes(std::string &s) {
  return reinterpret_cast<unsigned char *>(&s[0]);
}

void randomBytes(unsigned char *out, size_t len) {
  if (RAND_bytes(out, static_cast<int>(len)) != 1)
    throw std::runtime_error("RAND_bytes failed");
}

} // namespace

HopKeys generateHopKeys() {
  HopKeys keys;
  randomBytes(keys.forward.data(), keys.forward.size());
  randomBytes(keys.backward.data(), keys.backward.size());
  return keys;
}

std::string seal(const Key &key, const std::string &plaintext) {
  std::string out(NONCE_BYTES + plaintext.size() + TAG_BYTES, '\0');
  unsigned char *nonce = bytes(out);
  unsigned char *cipher = nonce + NONCE_BYTES;
  unsigned char *tag = cipher + plaintext.size();

  // A fresh random nonce per message: the keys live as long as the
  // process, so a counter would repeat across connections.
  randomBytes(nonce, NONCE_BYTES);

  Ctx ctx(EVP_CIPHER_CTX_new());
  int len = 0;
  if (!ctx ||
      EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, key.data(),
                         nonce) != 1 ||
      EVP_EncryptUpdate(ctx.get(), cipher, &len, bytes(plaintext),
                        static_cast<int>(plaintext.size())) != 1 ||
      EVP_EncryptFinal_ex(ctx.get(), cipher + len, &len) != 1 ||
      EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, TAG_BYTES, tag) !=
          1) {
    throw std::runtime_error("AES-GCM encryption failed");
  }
  return out;
}

std::optional<std::string> open(const Key &key, const std::string &sealed) {
  if (sealed.size() < OVERHEAD)
    return std::nullopt;

  const size_t cipherLen = sealed.size() - OVERHEAD;
  const unsigned char *nonce = bytes(sealed);
  const unsigned char *cipher = nonce + NONCE_BYTES;
  std::string tag = sealed.substr(NONCE_BYTES + cipherLen);
  std::string plain(cipherLen, '\0');

  Ctx ctx(EVP_CIPHER_CTX_new());
  int len = 0;
  if (!ctx ||
      EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, key.data(),
                         nonce) != 1 ||
      EVP_DecryptUpdate(ctx.get(), bytes(plain), &len, cipher,
                        static_cast<int>(cipherLen)) != 1 ||
      EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, TAG_BYTES,
                          bytes(tag)) != 1) {
    return std::nullopt;
  }
  // Fails if the tag does not match: wrong key or changed bytes.
  if (EVP_DecryptFinal_ex(ctx.get(), bytes(plain) + len, &len) != 1)
    return std::nullopt;
  return plain;
}

std::string frame(const std::string &payload) {
  const uint32_t n = static_cast<uint32_t>(payload.size());
  std::string out;
  out.reserve(4 + payload.size());
  out.push_back(static_cast<char>((n >> 24) & 0xff));
  out.push_back(static_cast<char>((n >> 16) & 0xff));
  out.push_back(static_cast<char>((n >> 8) & 0xff));
  out.push_back(static_cast<char>(n & 0xff));
  out += payload;
  return out;
}

void FrameReader::append(const char *data, size_t len) {
  buffer_.append(data, len);
}

std::optional<std::string> FrameReader::next() {
  if (bad_ || buffer_.size() < 4)
    return std::nullopt;
  const auto *b = reinterpret_cast<const unsigned char *>(buffer_.data());
  const uint32_t n = (uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) |
                     (uint32_t(b[2]) << 8) | uint32_t(b[3]);
  if (n > MAX_FRAME) {
    bad_ = true;
    return std::nullopt;
  }
  if (buffer_.size() < 4 + size_t(n))
    return std::nullopt;
  std::string payload = buffer_.substr(4, n);
  buffer_.erase(0, 4 + size_t(n));
  return payload;
}

Layers layersForHop(size_t index, const std::vector<HopKeys> &keys) {
  Layers layers;
  const size_t hops = keys.size();
  if (hops <= 1)
    return layers; // one hop: plain on both sides

  layers.framedClientSide = index > 0;
  layers.framedServerSide = index + 1 < hops;
  if (index == 0) {
    layers.path.assign(keys.begin() + 1, keys.end());
  } else {
    layers.own = keys[index];
  }
  return layers;
}

} // namespace onion
