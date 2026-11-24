#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sha256
{
const size_t DIGEST_SIZE = 32;

class Hasher
{
  public:
    Hasher();
    void Update(const void *data, size_t size);
    void Final(uint8_t digest[DIGEST_SIZE]);

  private:
    void Transform(const uint8_t *block);

    uint32_t m_state[8];
    uint64_t m_bit_count;
    uint8_t m_buffer[64];
    size_t m_buffered;
};

std::string ToHex(const uint8_t digest[DIGEST_SIZE]);
} // namespace sha256
