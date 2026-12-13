#ifndef REBORN_TRANSFER_COUNT_H
#define REBORN_TRANSFER_COUNT_H
#include <climits>
#include <cstdint>

struct transfer_data
{
  int byte, kilo, mega, giga;

  constexpr std::uint64_t bytes() const
  {
    return ((std::uint64_t(giga) * 1024 + mega) * 1024 + kilo) * 1024 + byte;
  }

  // Saturate only at the largest representable four-column record.
  constexpr void set_bytes(std::uint64_t n)
  {
    constexpr auto limit = (std::uint64_t(INT_MAX) + 1) * 1024 * 1024 * 1024 - 1;
    if(n > limit) n = limit;
    byte = static_cast<int>(n % 1024);
    kilo = static_cast<int>(n / 1024 % 1024);
    mega = static_cast<int>(n / 1048576 % 1024);
    giga = static_cast<int>(n / 1073741824);
  }
};
#endif
