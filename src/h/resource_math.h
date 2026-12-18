#ifndef REBORN_RESOURCE_MATH_H
#define REBORN_RESOURCE_MATH_H
#include "checked_numeric.h"
namespace resource_math
{
constexpr int add(int base, int delta)
{
  return checked_numeric::bounded_int(std::int64_t(base) + delta);
}
constexpr int subtract(int base, int delta)
{
  return checked_numeric::bounded_int(std::int64_t(base) - delta);
}
constexpr int stack(int value, int previous, int ceiling)
{
  const int sum = add(value, previous);
  return sum > ceiling ? ceiling : sum;
}
constexpr int gain(int current, int maximum, int amount)
{
  const int room = subtract(maximum, current);
  return amount < room ? amount : room;
}
constexpr bool valid_bit(int bit, int capacity) { return bit >= 0 && bit < capacity; }
}
#endif
