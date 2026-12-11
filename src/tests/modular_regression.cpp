// Owner-only C++17 tests. Link production assignments.c with unused sections discarded.
#include <cassert>
#include <cstring>
#include <string>
#include "../h/assignments.h"
#include "../h/social_limits.h"

// mud.h defines the engine's bool ABI as unsigned char.
extern unsigned char mprog_keyword_check(const char *, const char *);

static FILE *input(const std::string &s)
{
  FILE *fp = std::tmpfile();
  assert(fp);
  const auto written = std::fwrite(s.data(), 1, s.size(), fp);
  assert(written == s.size());
  std::rewind(fp);
  return fp;
}

int main()
{
  for(const char *line : {" 'katar' 1 95 grant 0 -1 -1\n", " 'elven' 1 95 grant 0 -1 -1\n",
                          " 'song' 1 95 grant 0 -1 -1\n", " 'bite' 1 95 grant 2 -1 -1\n"})
  {
    FILE *fp = input(line);
    SkillAssignment a{};
    char name[32];
    assert(read_definition_assignment(fp, name, sizeof(name), a));
    assert(a.present && a.level == 1 && a.adept == 95 && has_explicit_skill_grant(a.grant));
    assert(a.grant.automatic == (std::strcmp(name, "bite") == 0 ? 2 : 0));
    std::fclose(fp);
  }
  int id = -1;
  assert(parse_assignment_owner("159", ASSIGN_CLASS, id) && id == 159);
  assert(!parse_assignment_owner("160", ASSIGN_RACE, id));
  std::string text;
  FILE *fp = input(std::string(8192, 'a') + "~" + std::string(8193, 'b') + "~hi\nthere~missing");
  assert(social_text::field(fp, text, MAX_SOCIAL_TEMPLATE_BYTES) && text.size() == 8192);
  assert(!social_text::field(fp, text, MAX_SOCIAL_TEMPLATE_BYTES));
  assert(social_text::field(fp, text, MAX_SOCIAL_TEMPLATE_BYTES) && text == "hi\n\rthere");
  assert(!social_text::field(fp, text, MAX_SOCIAL_TEMPLATE_BYTES));
  std::fclose(fp);
  assert(!social_text::valid_template("$N", false));
  assert(!social_text::valid_template("$", true));
  assert(social_text::valid_template("$n waves at $N.", true));
  char buf[MAX_SOCIAL_OUTPUT_BYTES + 3] = {};
  char *cursor = buf;
  for(int i = 0; i < 2048; ++i)
    assert(social_text::append(cursor, buf + MAX_SOCIAL_OUTPUT_BYTES, "GREETING"));
  assert(!social_text::append(cursor, buf + MAX_SOCIAL_OUTPUT_BYTES, "!"));
  std::memcpy(cursor, "\r\n", 3);
  assert(std::strlen(buf) == 16386 && social_text::folded(buf).substr(16376) == "greeting\r\n");
  const std::string message = std::string(16000, 'a') + " waves politely\r\n";
  assert(mprog_keyword_check(message.c_str(), "waves"));
  assert(mprog_keyword_check(message.c_str(), "p WAVES politely"));
  assert(!mprog_keyword_check(message.c_str(), "wave"));
}
