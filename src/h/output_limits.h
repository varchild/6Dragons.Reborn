#ifndef REBORN_OUTPUT_LIMITS_H
#define REBORN_OUTPUT_LIMITS_H
#include <cstddef>

namespace descriptor_output
{
constexpr unsigned capacity = 512000;
// Retain the previous conservative two-byte prefix and terminator allowance.
constexpr bool fits(std::size_t queued, int encoded)
{
  return queued <= capacity - 3 && encoded >= 0 && static_cast<unsigned>(encoded) <= capacity - 3 - queued;
}

// Sink returns bytes sent, zero for would-block, interrupted for EINTR, otherwise fatal.
constexpr int interrupted = -2;
template<class Sink>
bool drain(const char *data, unsigned size, unsigned &offset, Sink sink)
{
  if(offset > size) return false;
  while(offset < size)
  {
    unsigned chunk = size - offset;
    if(chunk > 4096) chunk = 4096;
    const int sent = sink(data + offset, chunk);
    if(sent == interrupted) continue;
    if(sent < 0 || static_cast<unsigned>(sent) > chunk) return false;
    if(!sent) break;
    offset += static_cast<unsigned>(sent);
  }
  return true;
}
}
#endif
