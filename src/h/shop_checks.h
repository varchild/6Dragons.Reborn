#ifndef REBORN_SHOP_CHECKS_H
#define REBORN_SHOP_CHECKS_H
#include <climits>
#include <cstdint>

namespace shop_checks
{
constexpr bool keeper(int original, int recorded, int requested, bool occupied)
{
  return original == recorded && requested > 0 && original != requested && !occupied;
}
constexpr bool quantity(int n) { return n >= 1 && n <= 50; }
constexpr bool capacity(int current, int additional)
{
  return current >= 0 && additional >= 0 && current <= SHRT_MAX - additional;
}
inline bool quote(int unit, int n, int balance, int &total)
{
  if(unit <= 0 || !quantity(n)) return false;
  const std::int64_t amount = std::int64_t(unit) * n;
  if(amount > INT_MAX || amount + balance > INT_MAX) return false;
  total = static_cast<int>(amount);
  return true;
}
}
#endif
