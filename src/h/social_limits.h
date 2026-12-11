#ifndef REBORN_SOCIAL_LIMITS_H
#define REBORN_SOCIAL_LIMITS_H
#include <cctype>
#include <cstdio>
#include <string>

constexpr std::size_t MAX_SOCIAL_TEMPLATE_BYTES = 8192;
constexpr std::size_t MAX_SOCIAL_OUTPUT_BYTES = 16384;

struct SocialDraft
{
  std::string name, field, original, text;
};

namespace social_text
{
inline bool has_record_key(const std::string &out);

inline bool valid_template(const std::string &text, bool target)
{
  if(text.empty() || text.size() > MAX_SOCIAL_TEMPLATE_BYTES || text.find('~') != std::string::npos || has_record_key(text)) return false;
  for(std::size_t i = 0; i < text.size(); ++i)
    if(text[i] == '$')
    {
      if(++i == text.size()) return false;
      const std::string codes = target ? "nNieImMqQsSE" : "nemqs";
      if(codes.find(text[i]) == std::string::npos) return false;
    }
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
