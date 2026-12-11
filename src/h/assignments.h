#ifndef REBORN_ASSIGNMENTS_H
#define REBORN_ASSIGNMENTS_H

#include <stdio.h>

struct skill_type;

// -1 means unspecified; zero is explicit. Metadata is not learned state.
struct SkillGrant
{
  signed char automatic; // 0 off, 1 source cap, 2 class Ability at combined cap
  signed char starting;
  signed char advancement;
  signed char practice;
};

constexpr SkillGrant NO_SKILL_GRANT = {-1, -1, -1, -1};

struct SkillAssignment
{
  short level;
  short adept;
  bool present;
  SkillGrant grant;
};

enum AssignmentOwner { ASSIGN_CLASS, ASSIGN_RACE };
struct AssignmentEntry;

// Trivial, zero-initialized by CREATE. Owned by the enclosing skill; do not copy.
struct AssignmentList
{
  AssignmentEntry *entries;
  unsigned count;
  unsigned capacity;

  // Legacy acquisition-level readers only. No mutable array or second data store.
  short operator[](int owner) const;
};

SkillAssignment skill_assignment(const skill_type *skill, AssignmentOwner kind, int owner);
unsigned char set_skill_assignment(skill_type *skill, AssignmentOwner kind, int owner, int level, int adept,
                                   const SkillGrant *grant = nullptr);
void remove_skill_assignment(skill_type *skill, AssignmentOwner kind, int owner);
void clear_skill_assignments(skill_type *skill);
unsigned char parse_assignment_owner(const char *id, AssignmentOwner kind, int &owner);

// Definition-file payload readers. Stay on the current row on malformed input.
unsigned char read_assignment_owner(FILE *fp, AssignmentOwner kind, int &owner);
unsigned char read_definition_line(FILE *fp, char *line, size_t capacity);
unsigned char read_definition_assignment(FILE *fp, char *name, size_t name_size, SkillAssignment &assignment);
unsigned char has_explicit_skill_grant(const SkillGrant &grant);
void write_definition_assignment(FILE *fp, const char *name, const SkillAssignment &assignment);
unsigned char read_inline_skill_assignment(FILE *fp, skill_type *skill, AssignmentOwner kind);

// Enumerate runtime skill indices for one owner, in existing writer order.
// Start at -1; pass the previous result to continue. -1 ends enumeration.
int next_skill_assignment(AssignmentOwner kind, int owner, int after);

#endif
