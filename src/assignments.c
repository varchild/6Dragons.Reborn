#include <errno.h>
#include <string.h>
#include <type_traits>
#include "h/mud.h"

struct AssignmentEntry
{
  int owner;
  short level;
  short adept;
};

static_assert(std::is_trivial<AssignmentList>::value, "CREATE zero-initializes assignment storage");

static bool valid_owner(AssignmentOwner kind, int owner)
{
  return owner >= 0 && ((kind == ASSIGN_CLASS && owner < MAX_CLASS)
                     || (kind == ASSIGN_RACE && owner < MAX_RACE));
}

template <class Skill>
static auto assignment_list(Skill *skill, AssignmentOwner kind) -> decltype((skill->skill_level))
{
  return kind == ASSIGN_CLASS ? skill->skill_level : skill->race_level;
}

static unsigned lower_bound(const AssignmentList &list, int owner)
{
  unsigned lo = 0, hi = list.count;
  while(lo < hi)
  {
    unsigned mid = lo + (hi - lo) / 2;
    if(list.entries[mid].owner < owner)
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo;
}

static SkillAssignment get_assignment(const AssignmentList &list, int owner)
{
  unsigned at = lower_bound(list, owner);
  if(at < list.count && list.entries[at].owner == owner)
    return {list.entries[at].level, list.entries[at].adept, true};
  return {LEVEL_IMMORTAL, 95, false};
}

short AssignmentList::operator[](int owner) const
{
  // Invalid owner IDs cannot have an entry: mutation validates them.
  return get_assignment(*this, owner).level;
}

SkillAssignment skill_assignment(const SKILLTYPE *skill, AssignmentOwner kind, int owner)
{
  if(!skill || !valid_owner(kind, owner))
    return {LEVEL_IMMORTAL, 95, false};
  return get_assignment(assignment_list(skill, kind), owner);
}

bool set_skill_assignment(SKILLTYPE *skill, AssignmentOwner kind, int owner, int level, int adept)
{
  if(!skill || !valid_owner(kind, owner) || level < SHRT_MIN || level > SHRT_MAX || adept < SHRT_MIN || adept > SHRT_MAX)
    return false;
  AssignmentList &list = assignment_list(skill, kind);
  unsigned at = lower_bound(list, owner);
  if(at == list.count || list.entries[at].owner != owner)
  {
    if(list.count == list.capacity)
    {
      unsigned capacity = list.capacity ? list.capacity * 2 : 1;
      RECREATE(list.entries, AssignmentEntry, capacity);
      list.capacity = capacity;
    }
    memmove(list.entries + at + 1, list.entries + at, sizeof(*list.entries) * (list.count - at));
    ++list.count;
  }
  list.entries[at] = {owner, static_cast<short>(level), static_cast<short>(adept)};
  return true;
}

static void clear_list(AssignmentList &list)
{
  if(list.entries)
    DISPOSE(list.entries);
  list.count = list.capacity = 0;
}

void remove_skill_assignment(SKILLTYPE *skill, AssignmentOwner kind, int owner)
{
  if(!skill || !valid_owner(kind, owner))
    return;
  AssignmentList &list = assignment_list(skill, kind);
  unsigned at = lower_bound(list, owner);
  if(at == list.count || list.entries[at].owner != owner)
    return;
  --list.count;
  if(list.count == 0)
    clear_list(list);
  else
    memmove(list.entries + at, list.entries + at + 1, sizeof(*list.entries) * (list.count - at));
}

void clear_skill_assignments(SKILLTYPE *skill)
{
  clear_list(skill->skill_level);
  clear_list(skill->race_level);
}

bool parse_assignment_owner(const char *id, AssignmentOwner kind, int &owner)
{
  if(!id || !*id)
    return false;
  char *end;
  errno = 0;
  long value = strtol(id, &end, 10);
  if(end == id || *end || errno == ERANGE || value < 0 || value > INT_MAX || !valid_owner(kind, static_cast<int>(value)))
    return false;
  owner = static_cast<int>(value);
  return true;
}

static bool read_definition_line(FILE *fp, char *line, size_t capacity)
{
  size_t len = 0;
  bool valid = true;
  int c;
  while((c = getc(fp)) != EOF && c != '\n')
  {
    if(c == 0 || len == capacity - 1)
      valid = false;
    else
      line[len++] = static_cast<char>(c);
  }
  if(len && line[len - 1] == '\r')
    --len;
  line[len] = '\0';
  return c == '\n' && valid;
}

static char *horizontal_space(char *s)
{
  return s + strspn(s, " \t");
}

static bool read_assignment_number(char *&s, int min, int max, int &result)
{
  if(*s != ' ' && *s != '\t')
    return false;
  char *start = horizontal_space(s);
  if(!*start || *start == '\r' || *start == '\v' || *start == '\f')
    return false;
  errno = 0;
  long value = strtol(start, &s, 10);
  if(s == start || errno == ERANGE || value < min || value > max)
    return false;
  result = static_cast<int>(value);
  return true;
}

bool read_assignment_owner(FILE *fp, AssignmentOwner kind, int &owner)
{
  char line[64];
  char *value = line;
  return read_definition_line(fp, line, sizeof(line))
      && read_assignment_number(value, 0, INT_MAX, owner)
      && !*horizontal_space(value) && valid_owner(kind, owner);
}

bool read_definition_assignment(FILE *fp, char *name, size_t name_size, short &level, short &adept)
{
  char line[MIL];
  if(!read_definition_line(fp, line, sizeof(line)) || (*line != ' ' && *line != '\t'))
    return false;
  char *start = horizontal_space(line);
  const char quote = (*start == '\'' || *start == '"') ? *start++ : '\0';
  char *end = quote ? strchr(start, quote) : start + strcspn(start, " \t");
  if(!end || end == start || static_cast<size_t>(end - start) >= name_size)
    return false;
  char *numbers = end + (quote ? 1 : 0);
  int acquisition, maximum;
  if(!read_assignment_number(numbers, SHRT_MIN, SHRT_MAX, acquisition)
      || !read_assignment_number(numbers, SHRT_MIN, SHRT_MAX, maximum) || *horizontal_space(numbers))
    return false;
  *end = '\0';
  strcpy(name, start);
  level = static_cast<short>(acquisition);
  adept = static_cast<short>(maximum);
  return true;
}

bool read_inline_skill_assignment(FILE *fp, SKILLTYPE *skill, AssignmentOwner kind)
{
  char line[96];
  char *value = line;
  int owner, level, adept;
  return read_definition_line(fp, line, sizeof(line))
      && read_assignment_number(value, 0, INT_MAX, owner)
      && read_assignment_number(value, SHRT_MIN, SHRT_MAX, level)
      && read_assignment_number(value, SHRT_MIN, SHRT_MAX, adept)
      && !*horizontal_space(value) && set_skill_assignment(skill, kind, owner, level, adept);
}

int next_skill_assignment(AssignmentOwner kind, int owner, int after)
{
  if(!valid_owner(kind, owner) || after < -1 || after >= top_sn)
    return -1;
  for(int sn = after + 1; sn < top_sn; ++sn)
    if(IS_VALID_SN(sn) && skill_assignment(skill_table[sn], kind, owner).present)
      return sn;
  return -1;
}
