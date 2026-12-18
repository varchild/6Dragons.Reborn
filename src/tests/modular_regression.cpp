// Owner-only C++17 tests. Link production assignments.c with unused sections discarded.
#include <cassert>
#include <bitset>
#include <cstdio>
#include "../h/shop_checks.h"
#include "../h/sha256.h"
#include "../h/save_publication.h"
#include "../h/damage.h"
#include "../h/checked_numeric.h"
#include "../h/editor_checks.h"
#include "../h/resource_math.h"
#include "../h/skill_creation.h"
#include "../h/definition_publication.h"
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

static int roll_calls, roll_from, roll_to;
int number_range(int from, int to)
{
  ++roll_calls;
  roll_from = from;
  roll_to = to;
  return to;
}

static int sha_vectors()
{
  const struct Vector { std::string data; const char *expected; } vectors[] = {
    {"", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
    {"abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
    {"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"},
    {std::string(55, 'a'), "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
    {std::string(56, 'a'), "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
    {std::string(63, 'a'), "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
    {std::string(64, 'a'), "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
    {std::string(65, 'a'), "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"},
    {std::string("a\0b\xff", 4), "a37cc3026aae4d519e0b19c298fa913b4dccfdf0658cbccbb7deaa0226d5acdb"}
  };
  int failures = 0;
  for(const auto &v : vectors)
    for(int incremental : {0, 1})
    {
      SHA256_CTX ctx;
      SHA256_Init(&ctx);
      const auto *bytes = reinterpret_cast<const unsigned char *>(v.data.data());
      if(incremental)
      {
        for(std::size_t i = 0; i < v.data.size(); ++i) SHA256_Update(&ctx, bytes+i, 1);
      }
      else SHA256_Update(&ctx, bytes, v.data.size());
      unsigned char digest[32];
      SHA256_Final(digest, &ctx);
      char hex[65];
      for(unsigned i = 0; i < 32; ++i)
        std::snprintf(hex + 2*i, 3, "%02x", static_cast<unsigned>(digest[i]));
      std::printf("length=%zu incremental=%d %s\n", v.data.size(), incremental, hex);
      if(std::strcmp(hex, v.expected)) ++failures;
    }
  std::printf("SHA-256 standard mismatches: %d/18\n", failures);
  return failures ? 1 : 0;
}

void combat_regression();

int main(int argc, char **argv)
{
  if(argc == 2 && !std::strcmp(argv[1], "--sha256")) return sha_vectors();
  {
    static_assert(resource_math::add(INT_MAX, 1) == INT_MAX);
    static_assert(resource_math::subtract(INT_MIN, 5) == INT_MIN);
    static_assert(resource_math::gain(INT_MIN, INT_MAX, 42) == 42);
    static_assert(resource_math::gain(98, 100, 10) == 2);
    static_assert(resource_math::stack(INT_MAX, 1, 5000) == 5000);
    static_assert(resource_math::stack(-1, 3, 1000000) == 2);
    static_assert(!resource_math::valid_bit(-1, 160) && !resource_math::valid_bit(160, 160));
    static_assert(editor_checks::overlaps(1, 100, 20, 50) && !editor_checks::overlaps(1, 19, 20, 50));
    int low = 4, high = 5;
    assert(!editor_checks::range("2", "3x", 1, 100000, low, high) && low == 4 && high == 5);
    assert(!editor_checks::range("5", "2", 1, 100000, low, high));
    assert(editor_checks::range("1", "100000", 1, 100000, low, high));
    assert(!editor_checks::command_key("a b") && editor_checks::command_key("look"));
    assert(editor_checks::direction("10") == 10 && editor_checks::direction("explore") == 11);
    assert(editor_checks::direction("nw") == 7 && editor_checks::direction("north") == 0);
    for(const char *bad : {"", "12", "-1", "1oops", "invalid", "999999999999"})
      assert(editor_checks::direction(bad) == -1);
    assert(skill_creation::valid_name("energy drain"));
    for(const char *bad : {"", " empty", "bad ", "x~", "x\t", "a'b"}) assert(!skill_creation::valid_name(bad));
  }
#ifndef NDEBUG
  {
    char dir[] = "definition-test-XXXXXX";
    assert(mkdtemp(dir));
    const std::string file = std::string(dir) + "/fixture";
    using definition_publication::Output;
    { Output original(file.c_str()); assert(original.get()); std::fputs("old", original.get()); assert(original.finish()); }
    { Output aborted(file.c_str()); assert(aborted.get()); std::fputs("partial", aborted.get()); }
    FILE *input = std::fopen(file.c_str(), "r");
    assert(input && std::fgetc(input) == 'o' && std::fclose(input) == 0);
    { Output next(file.c_str()); assert(next.get()); std::fputs("new", next.get()); assert(next.finish()); }
    input = std::fopen(file.c_str(), "r");
    assert(input && std::fgetc(input) == 'n' && std::fclose(input) == 0);
    assert(unlink(file.c_str()) == 0 && rmdir(dir) == 0);
  }
#endif
  combat_regression();
  {
    static_assert(shop_checks::keeper(10, 10, 11, false));
    static_assert(!shop_checks::keeper(10, 10, 11, true));
    static_assert(!shop_checks::keeper(10, 11, 12, false));
    static_assert(!shop_checks::keeper(10, 10, 0, false));
    static_assert(shop_checks::capacity(SHRT_MAX - 50, 50));
    static_assert(!shop_checks::capacity(SHRT_MAX - 49, 50));
    int total = 9;
    for(int invalid : {-1, 0, 51}) assert(!shop_checks::quote(1, invalid, 0, total) && total == 9);
    assert(!shop_checks::quote(INT_MAX, 2, 0, total));
    assert(!shop_checks::quote(1, 1, INT_MAX, total));
    assert(shop_checks::quote(3, 50, 0, total) && total == 150);
  }
  {
    const int low = 1, high = 100, maximum = 108;
    for(int n : {low, 10, 20, 50, high, maximum})
    {
      short level = static_cast<short>(n);
      auto check = [](int result, int from, int to) {
        assert(roll_calls == 1 && roll_from == from && roll_to == to && result == to);
        roll_calls = 0;
      };
      check(damage_roll::nominal(level), n + 4, n + 20);
      check(damage_roll::low(level), n + 10, n + 30);
      check(damage_roll::medium(level), n + 20, n + 60);
      check(damage_roll::medium_high(level), n + 40, n + 120);
      check(damage_roll::high(level), 4*n, 6*n);
      check(damage_roll::extra_high(level), 4*n, 8*n);
      check(damage_roll::ludicrous(level), 6*n, 12*n);
      check(damage_roll::insane(level), 12*n, 16*n);
      check(damage_roll::maximum(level), 16*n, 20*n);
    }
  }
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
    std::uint64_t wide = 0;
    FILE *maximum_input = input("18446744073709551615");
    assert(checked_numeric::read(maximum_input, wide) && wide == UINT64_MAX);
    assert(!checked_numeric::read(maximum_input, wide) && wide == UINT64_MAX);
    std::fclose(maximum_input);
    std::int64_t signed_value = 0;
    assert(checked_numeric::parse("-9223372036854775808", signed_value) && signed_value == INT64_MIN);
    assert(checked_numeric::parse("9223372036854775807", signed_value) && signed_value == INT64_MAX);
    for(const char *bad : {"", " ", "+", "-", "+-1", "--1", "1|", "1x", "1||2", "-9223372036854775809"})
      assert(!checked_numeric::parse(bad, signed_value, true) && signed_value == INT64_MAX);
    assert(!checked_numeric::parse(std::string(256, '0'), n));
    assert(checked_numeric::fields("2| +3 -1", n, second) && n == 5 && second == -1);
    FILE *skills = input("0 95 100 101\n");
    for(int expected : {0, 95, 100}) assert(checked_numeric::proficiency(skills, n) && n == expected);
    assert(!checked_numeric::proficiency(skills, n) && n == 100 && std::getc(skills) == '\n');
    std::fclose(skills);
    transfer_data count{};
    count.set_bytes(1073741823);
    assert(count.mega == 1023 && count.kilo == 1023 && count.byte == 1023);
    count.set_bytes(count.bytes() + 1);
    assert(count.giga == 1 && !count.mega && !count.kilo && !count.byte);
    count.set_bytes(UINT64_MAX);
    assert(count.giga == INT_MAX && count.byte == 1023);
  }
  {
    for(int failure = 0; failure <= 7; ++failure)
    {
      int primary = 1, attempts = 0;
      auto result = failure == 0 ? PLAYER_SAVE_FAILED : player_publication::commit(
          failure != 1, failure != 2, failure != 3, failure != 4, [&]() {
            ++attempts;
            if(failure == 5) return PLAYER_SAVE_FAILED;
            primary = 2;
            return PLAYER_SAVE_OK;
          });
      result = player_publication::finish(result, failure != 6);
      assert(attempts == (failure >= 5));
      assert(primary == (failure >= 6 ? 2 : 1));
      assert(result == (failure < 6 ? PLAYER_SAVE_FAILED : failure == 6 ? PLAYER_SAVE_UNCERTAIN : PLAYER_SAVE_OK));
    }
    assert(player_publication::finish(PLAYER_SAVE_SKIPPED, false) == PLAYER_SAVE_SKIPPED);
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
  assert(social_text::complete_messages(social, true));
  assert(!social_text::complete_messages(social, false));
  auto ordinary = social;
  ordinary.others_no_arg = ordinary.others_auto = ordinary.others_found;
  assert(social_text::complete_messages(ordinary, false));
  ordinary.char_no_arg = nullptr;
  assert(!social_text::complete_messages(ordinary, true));
  auto pair = social_text::private_messages(social, true, false);
  assert(pair.actor == social.char_found && pair.partner == social.vict_found);
  assert(pair.partner != social.others_found);
  assert(!social_text::private_messages(social, false, false).partner);
  assert(!social_text::private_messages(social, true, true).partner);
  social.vict_found = nullptr;
  assert(!social_text::complete_messages(social, true));
  assert(!social_text::private_messages(social, true, false).actor);
  short affect_type = 0;
  assert(affect_identity::numeric_type("-1", affect_type) && affect_type == -1);
  assert(!affect_identity::numeric_type("40000", affect_type));
  assert(!affect_identity::numeric_type("5abc", affect_type));
  struct Identity { const char *name; int slot; } reserved{"reserved",95}, a{"a",39}, b{"b",39}, c{"c",44}, d{"d",95};
  Identity *table[] = {&reserved, &a, &b, &c, &d, nullptr};
  // Boot sees the loaded prefix; the editor excludes only the entry being changed.
  assert(affect_identity::slot_conflict(table, 2, b.slot) == &a);
  assert(affect_identity::slot_conflict(table, 4, d.slot) == &reserved);
  assert(affect_identity::slot_conflict(table, 6, 39, &a) == &b);
  assert(!affect_identity::slot_conflict(table, 6, 44, &c));
  assert(!affect_identity::slot_conflict(table, 6, 0, &c));
  assert(!affect_identity::slot_conflict(table, 6, SHRT_MAX, &c));
  assert(affect_identity::slot_conflict(table, 6, 95, &c) == &reserved && c.slot == 44);
  assert(affect_identity::unique_slot(table, 6, 3) == 44);
  assert(affect_identity::unique_index(table, 6, 44) == 3);
  for(int slot : {-1, 0, 39, 95, 777, 32768}) assert(affect_identity::unique_index(table, 6, slot) == -1);
  for(int bad : {-1, 0, 1, 2, 4, 5, 6}) assert(affect_identity::unique_slot(table, 6, bad) == -1);
  b.slot = 405;
  d.slot = 406;
  assert(affect_identity::unique_index(table, 6, 39) == 1);
  assert(affect_identity::unique_slot(table, 6, 2) == 405);
  assert(affect_identity::unique_index(table, 6, 406) == 4);
  assert(affect_identity::unique_index(table, 6, 95) == -1); // Player affects exclude reserved.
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
  using morph_identity::saved_id;
  assert(saved_id(1004, "OWL") == 1012 && saved_id(1004, "merchant") == 1014);
  assert(saved_id(1004, "") < 0 && saved_id(1004, "ow") < 0 && saved_id(1012, "") == 1012);
  assert(resolve(&merchant, "1001") == &wolf && !resolve(&merchant, "1004"));
  assert(resolve(&merchant, "OWL") == &owl && resolve(&merchant, "1004:merchant") == &merchant);
  assert(!resolve(&merchant, "1004:wolf") && !resolve(&merchant, "missing"));
  assert(!resolve(&merchant, "99999999999999") && !resolve(&merchant, "1004:"));
  owl.vnum = 1012;
  merchant.vnum = 1014;
  assert(resolve(&merchant, "1012:owl") == &owl && resolve(&merchant, "1014") == &merchant);
  assert(!resolve(&merchant, "1004") && !resolve(&merchant, "1004:owl"));
  assert(!morph_identity::valid_id(0) && !morph_identity::valid_id(-1) && !morph_identity::valid_id(1004));
  assert(morph_identity::conflict(&merchant, 1012, &merchant) == &owl);
  assert(!morph_identity::conflict(&merchant, 1014, &merchant) && merchant.vnum == 1014);
  assert(morph_identity::successor(1003) == 1005 && !morph_identity::successor(INT_MAX));
  Node created{morph_identity::successor(merchant.vnum), "newform", &merchant};
  Node copied{morph_identity::successor(created.vnum), "copyform", &created};
  assert(resolve(&copied, "newform") == &created && resolve(&copied, "1016:copyform") == &copied);
  assert(!morph_identity::valid_name("End") && !morph_identity::valid_name("20") && morph_identity::valid_name("owl"));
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
