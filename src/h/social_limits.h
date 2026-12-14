#ifndef REBORN_SOCIAL_LIMITS_H
#define REBORN_SOCIAL_LIMITS_H
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>

constexpr std::size_t MAX_SOCIAL_TEMPLATE_BYTES = 8192;
constexpr std::size_t MAX_SOCIAL_OUTPUT_BYTES = 16384;

struct SocialDraft
{
  std::string name, field, original, text;
  std::uint64_t session, revision;
  bool extended;
};

namespace social_text
{
// A complete, directly typed stop request takes effect even during command lag.
inline bool stop_pending(std::string_view input)
{
  for(auto end = input.find('\n'); end != input.npos; end = input.find('\n'))
  {
    auto line = input.substr(0, end);
    input.remove_prefix(end + 1);
    auto first = line.find_first_not_of(" \t");
    if(first == line.npos) continue;
    line.remove_prefix(first);
    line = line.substr(0, line.find_last_not_of(" \t\r") + 1);
    if(line.size() != 12 && line.size() != 15) continue;
    std::string command(line);
    for(char &c : command) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if(command == "xsocials off" || command == "xsocials revoke") return true;
  }
  return false;
}

constexpr bool mutually_allowed(std::uint64_t actor, std::uint64_t partner,
                                std::uint64_t target, std::uint64_t reciprocal)
{
  return actor && target && actor != target && partner == target && reciprocal == actor;
}

// Deliberately no room/observer output. Optional partner text may be absent.
struct PrivateMessages { const char *actor, *partner; };

template<class Entry>
PrivateMessages private_messages(const Entry &entry, bool targeted, bool self)
{
  if(!targeted) return {entry.char_no_arg, entry.others_no_arg};
  if(self) return {entry.char_auto, entry.others_auto};
  if(!entry.vict_found || !*entry.vict_found) return {nullptr, nullptr};
  return {entry.char_found, entry.vict_found};
}

inline bool safe_bytes(const std::string &text)
{
  for(unsigned char c : text)
    if((c < 32 && c != '\n' && c != '\r' && c != '\t') || c == 127 || c == 255) return false;
  return true;
}

inline bool has_record_key(const std::string &out);

inline bool valid_template(const std::string &text, bool target)
{
  if(text.empty() || text.size() > MAX_SOCIAL_TEMPLATE_BYTES || text.find('~') != std::string::npos || has_record_key(text) || !safe_bytes(text)) return false;
  for(std::size_t i = 0; i < text.size(); ++i)
    if(text[i] == '$')
    {
      if(++i == text.size()) return false;
      const std::string codes = target ? "nNieImMqQsSE" : "nemqs";
      if(codes.find(text[i]) == std::string::npos) return false;
    }
  return true;
}
template<class Entry>
bool complete_messages(const Entry &entry, bool extended)
{
  if(!entry.char_no_arg || (!extended && !entry.others_no_arg)) return false;
  if((entry.char_found || entry.others_found || entry.vict_found)
     && !(entry.char_found && entry.others_found && entry.vict_found)) return false;
  if((entry.others_auto && !entry.char_auto) || (!extended && entry.char_auto && !entry.others_auto)) return false;
  for(const char *text : {entry.char_no_arg, entry.others_no_arg})
    if(text && !valid_template(text, false)) return false;
  for(const char *text : {entry.char_found, entry.others_found, entry.vict_found, entry.char_auto, entry.others_auto})
    if(text && !valid_template(text, true)) return false;
  return true;
}

// Match fread_flagstring's LF/CR convention. Never publish a truncated prefix.
inline bool field(FILE *fp, std::string &out, std::size_t limit)
{
  out.clear();
  int c;
  do c = std::getc(fp); while(c != EOF && std::isspace(c));
  bool valid = true;
  for(; c != EOF && c != '~'; c = std::getc(fp))
  {
    if(c == '\r') continue;
    if(!c || out.size() >= limit || (c == '\n' && limit - out.size() < 2)) valid = false;
    if(!valid) continue;
    out += static_cast<char>(c);
    if(c == '\n') out += '\r';
  }
  return valid && c == '~' && !has_record_key(out);
}

inline bool has_record_key(const std::string &out)
{
  // Reject a missing tilde that would otherwise absorb the next definition key.
  for(auto pos = out.find('\n'); pos != std::string::npos; pos = out.find('\n', pos + 1))
  {
    auto start = out.find_first_not_of(" \t\r", pos + 1);
    if(start == std::string::npos) break;
    auto key = out.substr(start, out.find_first_of(" \t\r\n", start) - start);
    for(char &byte : key) byte = static_cast<char>(std::tolower(static_cast<unsigned char>(byte)));
    if(key == "#social" || key == "#end" || key == "end" || key == "name" || key == "charnoarg"
       || key == "othersnoarg" || key == "charfound" || key == "othersfound" || key == "victfound"
       || key == "charauto" || key == "othersauto") return true;
  }
  return false;
}

inline bool append(char *&cursor, const char *end, const char *text)
{
  while(*text)
  {
    if(cursor == end) return false;
    *cursor++ = *text++;
  }
  return true;
}

inline std::string folded(const char *text)
{
  std::string result(text ? text : "");
  for(char &c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return result;
}
}
#endif
