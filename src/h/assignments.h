#ifndef REBORN_ASSIGNMENTS_H
#define REBORN_ASSIGNMENTS_H

#include <stdio.h>

struct skill_type;

struct SkillAssignment
{
  short level;
  short adept;
  bool present;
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
unsigned char set_skill_assignment(skill_type *skill, AssignmentOwner kind, int owner, int level, int adept);
void remove_skill_assignment(skill_type *skill, AssignmentOwner kind, int owner);
void clear_skill_assignments(skill_type *skill);
unsigned char parse_assignment_owner(const char *id, AssignmentOwner kind, int &owner);

// Definition-file payload readers. Stay on the current row on malformed input.
unsigned char read_assignment_owner(FILE *fp, AssignmentOwner kind, int &owner);
unsigned char read_definition_assignment(FILE *fp, char *name, size_t name_size, short &level, short &adept);
unsigned char read_inline_skill_assignment(FILE *fp, skill_type *skill, AssignmentOwner kind);

// Enumerate runtime skill indices for one owner, in existing writer order.
// Start at -1; pass the previous result to continue. -1 ends enumeration.
int next_skill_assignment(AssignmentOwner kind, int owner, int after);

#endif
