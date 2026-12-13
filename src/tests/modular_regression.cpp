// Owner-only C++17 tests. Link production assignments.c with unused sections discarded.
#include <cassert>
#include <bitset>
#include <cstdio>
#include "../h/checked_numeric.h"
#include "../h/transfer_count.h"
#include "../h/engine_checks.h"
#include "../h/morph_identity.h"
#include "../h/output_limits.h"
#include "../h/wait_state.h"
#include "../h/affect_identity.h"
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
  {
    short n = 17, second = 5;
    assert(!checked_numeric::parse("32768", n) && n == 17);
    assert(checked_numeric::parse("-32768", n) && n == SHRT_MIN);
    assert(!checked_numeric::parse("9223372036854775807|1", n, true));
    assert(!checked_numeric::fields("3 4junk", n, second) && n == SHRT_MIN && second == 5);
    assert(checked_numeric::fields("+3 4", n, second) && n == 3 && second == 4);
    unsigned char flag = 1;
    assert(!checked_numeric::assign(flag, -1) && flag == 1);
    FILE *numbers = input("1|2 -1 108 109 201 208 209\n");
    assert(checked_numeric::read(numbers, n) && n == 3);
    for(int expected : {-1, 108, 80, 101, 108})
      assert(checked_numeric::level(numbers, n, 108, true) && n == expected);
    assert(!checked_numeric::level(numbers, n, 108, false) && n == 108);
    std::fclose(numbers);
    transfer_data count{};
    count.set_bytes(1073741823);
    assert(count.mega == 1023 && count.kilo == 1023 && count.byte == 1023);
    count.set_bytes(count.bytes() + 1);
    assert(count.giga == 1 && !count.mega && !count.kilo && !count.byte);
    count.set_bytes(UINT64_MAX);
    assert(count.giga == INT_MAX && count.byte == 1023);
  }
  using delay::calculate;
  static_assert(calculate(0, 12, false, false, 0, 0) == 12);
  static_assert(calculate(25, 12, false, false, 0, 0) == 25);
  static_assert(calculate(1, 12, true, true, 10, 9) == 12);
  static_assert(calculate(0, 12, false, true, 4, 9) == 0);
  static_assert(calculate(0, 12, false, true, 5, 9) == 22);
  static_assert(calculate(0, 0, false, false, 4, 1) == 0);
  static_assert(calculate(1, SHRT_MAX, false, false, 0, 0) == SHRT_MAX);
  static_assert(calculate(1, INT_MAX, false, false, INT_MAX, INT_MAX) == SHRT_MAX);
  static_assert(calculate(-1, INT_MIN, false, false, 5, INT_MIN) == 0);
  assert(social_text::stop_pending("look\nXSOCIALS REVOKE\r\n"));
  assert(social_text::stop_pending("xsocials off\n"));
  assert(!social_text::stop_pending("say xsocials off\nxsocials on\n"));
  static_assert(social_text::mutually_allowed(1, 2, 2, 1));
  static_assert(!social_text::mutually_allowed(1, 2, 3, 1));
  static_assert(!social_text::mutually_allowed(1, 2, 0, 0));
  static_assert(!social_text::mutually_allowed(1, 2, 2, 0));
  struct Messages {
    const char *char_no_arg, *others_no_arg, *char_found, *others_found, *vict_found, *char_auto, *others_auto;
  } social{"wave", nullptr, "actor", "observer", "partner", "self", nullptr};
  auto pair = social_text::private_messages(social, true, false);
  assert(pair.actor == social.char_found && pair.partner == social.vict_found);
  assert(pair.partner != social.others_found);
  assert(!social_text::private_messages(social, false, false).partner);
  assert(!social_text::private_messages(social, true, true).partner);
  social.vict_found = nullptr;
  assert(!social_text::private_messages(social, true, false).actor);
  short affect_type = 0;
  assert(affect_identity::numeric_type("-1", affect_type) && affect_type == -1);
  assert(!affect_identity::numeric_type("40000", affect_type));
  assert(!affect_identity::numeric_type("5abc", affect_type));
  struct Identity { const char *name; int slot; } reserved{"reserved",95}, a{"a",39}, b{"b",39}, c{"c",44}, d{"d",95};
  Identity *table[] = {&reserved, &a, &b, &c, &d, nullptr};
  assert(affect_identity::unique_slot(table, 6, 3) == 44);
  assert(affect_identity::unique_index(table, 6, 44) == 3);
  for(int slot : {-1, 0, 39, 95, 777, 32768}) assert(affect_identity::unique_index(table, 6, slot) == -1);
  for(int bad : {-1, 0, 1, 2, 4, 5, 6}) assert(affect_identity::unique_slot(table, 6, bad) == -1);
  unsigned progress = 0;
  int attempts = 0;
  assert(descriptor_output::drain("abc", 3, progress, [&](const char *, unsigned n) {
    return attempts++ ? static_cast<int>(n) : descriptor_output::interrupted;
  }) && attempts == 2 && progress == 3);
  progress = 0;
  assert(descriptor_output::drain("abc", 3, progress, [](const char *, unsigned) { return 0; }) && !progress);
  assert(!descriptor_output::drain("abc", 3, progress, [](const char *, unsigned) { return -1; }));
  assert(!descriptor_output::drain("abc", 3, progress, [](const char *, unsigned) { return 4; }));
  assert(descriptor_output::drain("abc", 3, progress, [](const char *, unsigned) { return 1; }) && progress == 3);
  assert(!social_text::valid_template("$Q", false));
  assert(!social_text::valid_template("$N", false));
  assert(social_text::valid_template("$n waves.", false));
  assert(!social_text::valid_template("\033[2J", true));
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
  for(const char *line : {" 'bite' 1 95 grant 2 3 -1\n", " 'bite' 1 95 grant 2 -1 1\n",
                          " 'bite' 1 95 grant 0 -1 -1 practice 2\n"})
  {
    FILE *fp = input(line);
    SkillAssignment a{};
    char name[32];
    assert(!read_definition_assignment(fp, name, sizeof(name), a));
    std::fclose(fp);
  }
  {
    FILE *fp = input(" 'bite' 1 95 grant 1 3 1 practice 0\n");
    SkillAssignment a{};
    char name[32];
    assert(read_definition_assignment(fp, name, sizeof(name), a));
    assert(a.grant.practice == 0 && a.grant.starting == 3);
    std::fclose(fp);
  }
  using namespace engine_checks;
  int grant = 0;
  assert(progression(" 5", grant) && grant == 5);
  assert(!progression("101", grant) && !progression("5 extra", grant) && grant == 5);
  assert(combined_ability(2, true) && combined_ability(-1, true) && !combined_ability(1, true));
  assert(merge_initial(-1, grant, 2) == 2 && merge_initial(-1, grant, 95) == 5);
  assert(merge_initial(merge_initial(-1, 3, 1), 3, 5) == 3);
  assert(common(45, 569, true, true, true) && !common(0, 569, true, true, true));
  assert(!common(-1, 569, true, true, true) && !common(15, 569, true, false, true));
  assert(!common(45, 569, true, true, false));
  for(int bits = 0; bits < 16; ++bits)
    assert(awaiting_name(bits & 1, bits & 2, bits & 4, bits & 8) == (bits == 15));
  std::bitset<160> identities;
  identities.set(159);
  assert(!named_denial(true, true, true, identities, 159));
  assert(named_denial(true, false, false, identities, 80));
  assert(named_denial(true, true, true, identities, 80));
  assert(!named_denial(true, true, false, identities, 80));
  assert(named_denial(true, true, true, identities, 160));
  struct Node { int vnum; const char *name; Node *next; };
  Node wolf{1001, "wolf", nullptr}, owl{1004, "owl", &wolf}, merchant{1004, "merchant", &owl};
  using morph_identity::resolve;
  assert(resolve(&merchant, "1001") == &wolf && !resolve(&merchant, "1004"));
  assert(resolve(&merchant, "OWL") == &owl && resolve(&merchant, "1004:merchant") == &merchant);
  assert(!resolve(&merchant, "1004:wolf") && !resolve(&merchant, "missing"));
  assert(!resolve(&merchant, "99999999999999") && !resolve(&merchant, "1004:"));
  assert(descriptor_output::fits(512000 - 3, 0) && !descriptor_output::fits(512000 - 3, 1));
  assert(!descriptor_output::fits(0, -1));
  unsigned offset = 0;
  std::string sent;
  assert(descriptor_output::drain("abcdef", 6, offset, [&](const char *p, unsigned) {
    if(!sent.empty()) return 0;
    sent.append(p, 2); return 2;
  }) && offset == 2);
  assert(descriptor_output::drain("abcdef", 6, offset, [&](const char *p, unsigned n) {
    sent.append(p, n); return static_cast<int>(n);
  }) && offset == 6 && sent == "abcdef");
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
