#ifndef REBORN_MORPH_IDENTITY_H
#define REBORN_MORPH_IDENTITY_H
#include <charconv>
#include <climits>
#include <string_view>
#include <system_error>

namespace morph_identity
{
inline bool equal(std::string_view a, std::string_view b)
{
  if(a.size() != b.size()) return false;
  auto fold = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
  for(std::size_t i = 0; i < a.size(); ++i)
    if(fold(a[i]) != fold(b[i])) return false;
  return true;
}

inline bool valid_id(int id) { return id > 0 && id != 1004; }
inline int successor(int id) { return id == INT_MAX ? 0 : id == 1003 ? 1005 : id + 1; }

inline bool valid_name(std::string_view name)
{
  for(unsigned char c : name) if(c < 32 || c == 127) return false;
  return !name.empty() && name.front() != '\'' && name.front() != '"' && !equal(name, "End")
      && name.find_first_of(" :~\t\r\n\v\f") == name.npos && name.find_first_not_of("0123456789") != name.npos;
}

template<class Node>
Node *conflict(Node *first, int id, const Node *self = nullptr)
{
  for(auto *node = first; node; node = node->next)
    if(node != self && node->vnum == id) return node;
  return nullptr;
}

// Only saved identities may use the retired, formerly shared number.
inline int saved_id(int id, std::string_view name)
{
  if(id != 1004) return id;
  if(equal(name, "owl")) return 1012;
  if(equal(name, "merchant")) return 1014;
  return -1;
}

// Administrative syntax: exact name, positive decimal ID, or ID:name.
template<class Node>
Node *resolve(Node *first, std::string_view key)
{
  if(key.empty()) return nullptr;
  int id = 0;
  auto colon = key.find(':');
  if(colon != key.npos || key.find_first_not_of("0123456789") == key.npos)
  {
    auto number = key.substr(0, colon);
    auto end = number.data() + number.size();
    auto parsed = std::from_chars(number.data(), end, id);
    if(parsed.ec != std::errc{} || parsed.ptr != end || id <= 0) return nullptr;
    if(colon == key.npos) key = {};
    else if((key = key.substr(colon + 1)).empty()) return nullptr;
  }
  Node *match = nullptr;
  for(auto *node = first; node; node = node->next)
    if((!id || node->vnum == id) && (key.empty() || (node->name && equal(key, node->name))))
    {
      if(match) return nullptr;
      match = node;
    }
  return match;
}
}
#endif
