#ifndef REBORN_CHECKED_NUMERIC_H
#define REBORN_CHECKED_NUMERIC_H
#include <charconv>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace checked_numeric
{
template<class T, class S>
constexpr bool assign(T &out, S value)
{
  static_assert(std::is_integral_v<T> && std::is_integral_v<S>);
  if constexpr(std::is_signed_v<S>)
    if(value < 0)
    {
      if constexpr(!std::is_signed_v<T>) return false;
      if(static_cast<std::intmax_t>(value) < (std::numeric_limits<T>::min)()) return false;
      out = static_cast<T>(value);
      return true;
    }
  if(static_cast<std::uintmax_t>(value) > static_cast<std::uintmax_t>((std::numeric_limits<T>::max)())) return false;
  out = static_cast<T>(value);
  return true;
}

// Gameplay intermediates only. Persistent/input conversions must use assign/read instead.
constexpr int bounded_int(std::int64_t value)
{
  constexpr int bottom = (std::numeric_limits<int>::min)();
  constexpr int top = (std::numeric_limits<int>::max)();
  return value < bottom ? bottom : value > top ? top : static_cast<int>(value);
}

inline bool space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
inline void trim(std::string_view &s)
{
  while(!s.empty() && space(s.front())) s.remove_prefix(1);
  while(!s.empty() && space(s.back())) s.remove_suffix(1);
}

// Legacy | is addition, not a bitwise OR. Limit work and never overflow a signed sum.
template<class T>
bool parse(std::string_view s, T &out, bool composite = false)
{
  trim(s);
  if(s.empty() || s.size() > 255) return false;
  std::int64_t total = 0;
  for(;;)
  {
    if(s.empty()) return false;
    if(s.front() == '+')
    {
      s.remove_prefix(1);
      if(s.empty() || s.front() == '-') return false;
    }
    if constexpr(std::is_unsigned_v<T>)
    {
      if(total == 0 && s.front() != '-' && (!composite || s.find('|') == s.npos))
      {
        std::uint64_t n;
        auto r = std::from_chars(s.data(), s.data()+s.size(), n);
        return r.ec == std::errc{} && r.ptr == s.data()+s.size() && assign(out, n);
      }
    }
    std::int64_t n;
    auto r = std::from_chars(s.data(), s.data()+s.size(), n);
    if(r.ec != std::errc{} || (n > 0 && total > INT64_MAX - n) || (n < 0 && total < INT64_MIN - n)) return false;
    total += n;
    if(r.ptr == s.data()+s.size()) return assign(out, total);
    if(!composite || *r.ptr != '|') return false;
    s.remove_prefix(static_cast<std::size_t>(r.ptr - s.data()) + 1);
    while(!s.empty() && space(s.front())) s.remove_prefix(1);
  }
}

template<class T>
bool read(FILE *fp, T &out, std::int64_t lower = INT64_MIN, std::int64_t upper = INT64_MAX)
{
  char token[255];
  std::size_t used = 0;
  int c;
  do c = std::getc(fp); while(c != EOF && std::isspace(c));
  while(c != EOF && !std::isspace(c))
  {
    if(used == sizeof(token)) return false;
    token[used++] = static_cast<char>(c);
    const bool next = c == '|';
    c = std::getc(fp);
    if(next) while(c != EOF && std::isspace(c)) c = std::getc(fp);
  }
  if(c != EOF && c != ' ' && std::ungetc(c, fp) == EOF) return false;
  if(std::ferror(fp)) return false;
  const std::string_view text(token, used);
  if(lower == INT64_MIN && upper == INT64_MAX) return parse(text, out, true);
  std::int64_t n;
  return parse(text, n, true) && n >= lower && n <= upper && assign(out, n);
}

template<class T, class... Tail>
bool fields(std::string_view line, T &first, Tail &...tail)
{
  trim(line);
  auto len = line.find_first_of(" \t\r\n");
  while(len != line.npos && len > 0 && line[len-1] == '|')
  {
    const auto component = line.find_first_not_of(" \t\r\n", len);
    if(component == line.npos) return false;
    len = line.find_first_of(" \t\r\n", component);
  }
  T value{};
  if(!parse(line.substr(0,len), value, true)) return false;
  if constexpr(sizeof...(tail))
  {
    if(len == line.npos || !fields(line.substr(len), tail...)) return false;
  }
  else if(len != line.npos) return false;
  first = value;
  return true;
}

inline bool proficiency(FILE *fp, short &out)
{
  return read(fp, out, 0, 100);
}

inline bool level(FILE *fp, short &out, int limit, bool optional)
{
  int n;
  if(!read(fp, n, optional ? -1 : 0, std::int64_t(limit) + 100)) return false;
  return assign(out, n <= limit ? n : n > 200 ? n - 100 : 80);
}
}
#endif
