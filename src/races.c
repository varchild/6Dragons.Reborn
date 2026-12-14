#include <vector>
#include "h/mud.h"
#include "h/files.h"
#include "h/languages.h"
#include "h/key.h"
#include "h/polymorph.h"
#include <cstring>
#ifndef WIN32
#include <unistd.h>
#endif

int                     get_risflag(char *flag);
int                     get_langflag(char *flag);
int                     get_langnum(char *flag);
int                     get_defenseflag(char *flag);
int                     get_attackflag(char *flag);

static bool load_race_file(const char *fname);

struct RaceCapabilityDescriptor
{
  RaceCapability bit;
  const char *token;
};

static const RaceCapabilityDescriptor race_capability_descriptors[] = {
  { RACE_CAP_NATURAL_FLIGHT, "natural-flight" },
  { RACE_CAP_NATURAL_CLAWS, "natural-claws" },
  { RACE_CAP_NATURAL_BITE, "natural-bite" },
  { RACE_CAP_FUNCTIONAL_WINGS, "functional-wings" },
  { RACE_CAP_ENHANCED_SMELL, "enhanced-smell" },
  { RACE_CAP_NATURAL_TALONS, "natural-talons" },
  { RACE_CAP_AQUATIC_MOVEMENT, "aquatic-movement" },
  { RACE_CAP_WATER_BREATHING, "water-breathing" }
};

static const unsigned supported_race_capabilities =
    RACE_CAP_NATURAL_FLIGHT | RACE_CAP_NATURAL_CLAWS | RACE_CAP_NATURAL_BITE
    | RACE_CAP_FUNCTIONAL_WINGS | RACE_CAP_ENHANCED_SMELL | RACE_CAP_NATURAL_TALONS
    | RACE_CAP_AQUATIC_MOVEMENT | RACE_CAP_WATER_BREATHING;

unsigned named_race_capability(const char *token)
{
  for(const RaceCapabilityDescriptor &entry : race_capability_descriptors)
    if(!str_cmp(token, entry.token)) return entry.bit;
  return 0;
}

bool race_has_capability(int id, RaceCapability capability)
{
  if(!valid_race_id(id))
    return false;
  for(const RaceCapabilityDescriptor &entry : race_capability_descriptors)
    if(entry.bit == capability)
      return (race_table[id]->capabilities & capability) != 0;
  return false; /* Combined masks and unsupported bits are not individual capabilities. */
}

bool character_has_racial_capability(const CHAR_DATA *ch, RaceCapability capability, int related_sn)
{
  if(!ch || (capability != RACE_CAP_NATURAL_FLIGHT && IS_NPC(ch))
     || !race_has_capability(ch->race, capability))
    return false;
  if(related_sn > 0 && related_sn < top_sn && IS_VALID_SN(related_sn) && ch->morph && ch->morph->morph
     && VLD_STR(ch->morph->morph->no_skills)
     && is_name(skill_table[related_sn]->name, ch->morph->morph->no_skills))
    return false;
  return true;
}

bool race_allows_ordinary_creation(int id)
{
  return valid_race_id(id) && !race_table[id]->ordinary_creation_disabled;
}

void                    write_race_file(int ra);
int                     MAX_PC_RACE;

RACE_TYPE              *race_table[MAX_RACE];

const char             *const npc_race[MAX_NPC_RACE] = {
  "human", "elf", "dwarf", "halfling", "pixie", "ogre", // 5 with human zero
  "orc", "troll", "shade", "goblin", "drow", "gnome", // 11
  "centaur", "dragon", "vampire", "celestial", "demon", "mindflayer", // 17

/* Above this line should be all player races */
  "ant", "ape", "baboon", "bat", "bear",  // 22
  "bee", "beetle", "boar", "bugbear", "cat", "dog", // 28
  "plant", "ferret", "fly", "gargoyle", "gelatin", "ghoul", // 34
  "gnoll", "r29", "golem", "gorgon", "harpy", // 39
  "hobgoblin", "kobold", "locust", "lycanthrope", "minotaur", // 44
  "mold", "mule", "neanderthal", "ooze", "r43", "rat",  // 50
  "rustmonster", "shadow", "shapeshifter", "shrew", "shrieker", "skeleton", // 56
  "slime", "snake", "spider", "stirge", "thoul", "troglodyte",  // 62
  "undead", "wight", "wolf", "worm", "zombie", "bovine",  // 68
  "canine", "feline", "porcine", "mammal", "rodent", "avis",  // 74
  "reptile", "amphibian", "fish", "crustacean", "insect", "spirit", // 80
  "magical", "horse", "animal", "humanoid", "monster", "god", // 86
  "avian", "badger", "beaver", "wolverine", "lion"  // 92
};

char                   *const raceflags[] = {
  (char *)"advanced"
};

int                     get_raceflag(char *flag);

void free_all_races(void)
{
  int                     hash, loopa;

  for(hash = 0; hash < MAX_RACE; hash++)
  {
    for(loopa = 0; loopa < MAX_WHERE_NAME; loopa++)
      if(race_table[hash]->where_name[loopa])
        STRFREE(race_table[hash]->where_name[loopa]);
    DISPOSE(race_table[hash]);
  }
}

/*
 * Create an instance of a new race.   -Shaddai
 */
bool create_new_race(int race, char *argument)
{
  int                     i = 0;

  if(!VLD_STR(argument))
    return FALSE;
  if(!registry_name_available(true, race, argument) || valid_race_id(race) || !race_table[race])
    return FALSE;
  for(i = 0; i < MAX_WHERE_NAME; i++)
    race_table[race]->where_name[i] = STRALLOC(where_name[i]);
  argument[0] = UPPER(argument[0]);
  snprintf(race_table[race]->race_name, 16, "%-.16s", argument);
  race_table[race]->sdbonus = 0;
  race_table[race]->base_str = 0;
  race_table[race]->base_dex = 0;
  race_table[race]->base_wis = 0;
  race_table[race]->base_int = 0;
  race_table[race]->base_con = 0;
  race_table[race]->base_cha = 0;
  race_table[race]->base_lck = 0;
  race_table[race]->hit = 0;
  race_table[race]->mana = 0;
  xCLEAR_BITS(race_table[race]->affected);
  race_table[race]->resist = 0;
  race_table[race]->suscept = 0;
  race_table[race]->language = 0;
  race_table[race]->alignment = 0;
  race_table[race]->minalign = 0;
  race_table[race]->maxalign = 0;
  race_table[race]->ac_plus = 0;
  race_table[race]->exp_multiplier = 0;
  xCLEAR_BITS(race_table[race]->attacks);
  xCLEAR_BITS(race_table[race]->defenses);
  race_table[race]->height = 0;
  race_table[race]->weight = 0;
  race_table[race]->hunger_mod = 0;
  race_table[race]->thirst_mod = 0;
  race_table[race]->mana_regen = 0;
  race_table[race]->hp_regen = 0;
  race_table[race]->race_recall = 0;
  return TRUE;
}

/*
 * Load in all the race files.
 */
void load_races()
{
  FILE                   *fpList;
  const char             *filename;
  char                    racelist[256];
  int                     i;

  // Boot only: a live reload must stage registry and assignment replacements together.
  static bool started = false;
  if(started)
  {
    bug("%s: live race registry reload is unsupported", __FUNCTION__);
    return;
  }
  started = true;
  MAX_PC_RACE = 0;
  /*
   * Pre-init the race_table with blank races
   */
  for(i = 0; i < MAX_RACE; i++)
    race_table[i] = NULL;

  snprintf(racelist, 256, "%s%s", RACEDIR, RACE_LIST);
  if((fpList = FileOpen(racelist, "r")) == NULL)
  {
    perror(racelist);
    exit(1);
  }

  for(;;)
  {
    filename = feof(fpList) ? "$" : fread_word(fpList);
    if(filename[0] == '$')
      break;

    if(!load_race_file(filename))
    {
      bug("Cannot load race file: %s", filename);
    }
    else
      ; /* load_race_file tracks highest loaded stable identifier plus one. */
  }
  for(i = 0; i < MAX_RACE; i++)
  {
    if(race_table[i] == NULL)
    {
      CREATE(race_table[i], struct race_type, 1);

      snprintf(race_table[i]->race_name, 16, "%s", "unused");
    }
  }
  FileClose(fpList);
  return;
}

static bool try_write_race_file(int ra)
{
  FILE                   *fpout;
  char                    filename[MIL];
  struct race_type       *race;
  int                     i;
  int                     x;

  if(!valid_race_id(ra) || !resolve_named_restrictions())
  {
    bug("write_race_file: invalid race index or unresolved restrictions [%d].", ra);
    return false;
  }
  race = race_table[ra];

  if(race->capabilities & ~supported_race_capabilities)
  {
    bug("write_race_file: unsupported capabilities for race %d: %u", ra, race->capabilities);
    return false;
  }
  snprintf(filename, MIL, "%s%s.race", RACEDIR, race->race_name);
  if((fpout = FileOpen(filename, "w+")) == NULL)
  {
    bug("Cannot open: %s for writing", filename);
    return false;
  }

  if(VLD_STR(race->race_name))
    fprintf(fpout, "Name        %s~\n", race->race_name);
  fprintf(fpout, "Race        %d\n", ra);
  fprintf(fpout, "SDbonus     %d\n", race->sdbonus);
  fprintf(fpout, "Base_Str    %d\n", race->base_str);
  fprintf(fpout, "Base_Dex    %d\n", race->base_dex);
  fprintf(fpout, "Base_Wis    %d\n", race->base_wis);
  fprintf(fpout, "Base_Int    %d\n", race->base_int);
  fprintf(fpout, "Base_Con    %d\n", race->base_con);
  fprintf(fpout, "Base_Cha    %d\n", race->base_cha);
  fprintf(fpout, "Base_Lck    %d\n", race->base_lck);
  fprintf(fpout, "Hit         %d\n", race->hit);
  fprintf(fpout, "Mana        %d\n", race->mana);
  fprintf(fpout, "Affected    %s\n", print_bitvector(&race->affected));
  fprintf(fpout, "Resist      %d\n", race->resist);
  fprintf(fpout, "Suscept     %d\n", race->suscept);
  fprintf(fpout, "Language    %d\n", race->language);
  fprintf(fpout, "Align       %d\n", race->alignment);
  fprintf(fpout, "Min_Align   %d\n", race->minalign);
  fprintf(fpout, "Max_Align   %d\n", race->maxalign);
  fprintf(fpout, "AC_Plus     %d\n", race->ac_plus);
  fprintf(fpout, "Exp_Mult    %d\n", race->exp_multiplier);
  if(!xIS_EMPTY(race->attacks))
    fprintf(fpout, "Attacks     %s\n", print_bitvector(&race->attacks));
  if(!xIS_EMPTY(race->defenses))
    fprintf(fpout, "Defenses    %s\n", print_bitvector(&race->defenses));
  fprintf(fpout, "Height      %d\n", race->height);
  fprintf(fpout, "Weight      %d\n", race->weight);
  fprintf(fpout, "Flags	      %s\n", print_bitvector(&race->flags));
  if(race->ordinary_creation_disabled)
    fprintf(fpout, "Creation    0\n");
  if(race->capabilities)
  {
    fprintf(fpout, "Capabilities");
    for(const RaceCapabilityDescriptor &entry : race_capability_descriptors)
      if(race_has_capability(ra, entry.bit))
        fprintf(fpout, " %s", entry.token);
    fprintf(fpout, "\n");
  }
  fprintf(fpout, "Hunger_Mod  %d\n", race->hunger_mod);
  fprintf(fpout, "Thirst_mod  %d\n", race->thirst_mod);
  fprintf(fpout, "Mana_Regen  %d\n", race->mana_regen);
  fprintf(fpout, "HP_Regen    %d\n", race->hp_regen);
  fprintf(fpout, "Race_Recall %d\n", race->race_recall);
  for(i = 0; i < MAX_WHERE_NAME; i++)
    fprintf(fpout, "WhereName  %s~\n", race->where_name[i]);

  for(x = next_skill_assignment(ASSIGN_RACE, ra, -1); x >= 0; x = next_skill_assignment(ASSIGN_RACE, ra, x))
  {
    const SkillAssignment assignment = skill_assignment(skill_table[x], ASSIGN_RACE, ra);
    write_definition_assignment(fpout, skill_table[x]->name, assignment);
  }
  fprintf(fpout, "End\n");
  const bool ok = fflush(fpout) == 0 && !ferror(fpout);
  FileClose(fpout);
  return ok;
}

void write_race_file(int ra)
{
  if(!try_write_race_file(ra)) bug("Failed to save race %d", ra);
}

static bool load_race_file(const char *fname)
{
  char                    buf[MSL];
  const char             *word;
  char                   *race_name = NULL;
  bool                    fMatch;
  struct race_type       *race;
  int                     ra = -1;
  FILE                   *fp;
  int                     i, wear = 0;

  snprintf(buf, MSL, "%s%s", RACEDIR, fname);
//  snprintf(buf, MSL, "%s", fname);
  if((fp = FileOpen(buf, "r")) == NULL)
  {
    perror(buf);
    return FALSE;
  }

  CREATE(race, struct race_type, 1);
  for(i = 0; i < MAX_WHERE_NAME; i++)
    race->where_name[i] = STRALLOC(where_name[i]);
  std::vector<SkillAssignment> pending(static_cast<unsigned>(top_sn));
  bool invalid = false, seen_creation = false, seen_capabilities = false;

  for(;;)
  {
    word = fread_word(fp);
    if(!*word || feof(fp) || ferror(fp))
    {
      invalid = true;
      word = "End";
    }
    fMatch = FALSE;

    switch (UPPER(word[0]))
    {
      case '*':
        fMatch = TRUE;
        fread_to_eol(fp);
        break;

      case 'A':
        KEY("Align", race->alignment, fread_number(fp));
        KEY("AC_Plus", race->ac_plus, fread_number(fp));
        KEY("Affected", race->affected, fread_bitvector(fp));
        KEY("Attacks", race->attacks, fread_bitvector(fp));
        break;

      case 'B':
        KEY("Base_Dex", race->base_dex, fread_number(fp));
        KEY("Base_Int", race->base_int, fread_number(fp));
        KEY("Base_Lck", race->base_lck, fread_number(fp));
        KEY("Base_Con", race->base_con, fread_number(fp));
        KEY("Base_Cha", race->base_cha, fread_number(fp));
        KEY("Base_Wis", race->base_wis, fread_number(fp));
        KEY("Base_Str", race->base_str, fread_number(fp));
        break;

      case 'C':
        if(!str_cmp(word, "Creation") || !str_cmp(word, "Capabilities"))
        {
          const bool creation = !str_cmp(word, "Creation");
          bool &seen = creation ? seen_creation : seen_capabilities;
          char line[160];
          const bool complete = read_definition_line(fp, line, sizeof(line));
          char *token = line + strspn(line, " \t");
          size_t length = strlen(token);
          while(length && (token[length - 1] == ' ' || token[length - 1] == '\t'))
            token[--length] = '\0';
          unsigned parsed_capabilities = 0;
          bool malformed = !complete || seen;
          if(creation)
            malformed = malformed || (strcmp(token, "0") && strcmp(token, "1"));
          else
          {
            char *part = token;
            if(!*part)
              malformed = true;
            while(*part && !malformed)
            {
              char *end = part;
              while(*end && *end != ' ' && *end != '\t')
                ++end;
              const char separator = *end;
              *end = '\0';
              unsigned bit = named_race_capability(part);
              if(!bit || (parsed_capabilities & bit))
                malformed = true;
              parsed_capabilities |= bit;
              if(!separator)
                break;
              part = end + 1;
              while(*part == ' ' || *part == '\t')
                ++part;
            }
          }
          if(malformed)
          {
            bug("load_race_file: malformed or repeated %s for race ID %d", creation ? "Creation" : "Capabilities", ra);
            invalid = true;
          }
          else if(creation)
            race->ordinary_creation_disabled = !strcmp(token, "0");
          else
            race->capabilities = parsed_capabilities;
          seen = true;
          fMatch = TRUE;
        }
        break;

      case 'D':
        KEY("Defenses", race->defenses, fread_bitvector(fp));
        break;

      case 'E':
        if(!str_cmp(word, "End"))
        {
          FileClose(fp);
          if(invalid || ra < 0 || ra >= MAX_RACE || !VLD_STR(race_name) || strlen(race_name) >= sizeof(race->race_name) || !str_cmp(race_name, "unused"))
          {
            bug("Load_race_file: invalid definition %s (%d)", fname, ra);
            if(race_name)
              STRFREE(race_name);
            for(i = 0; i < MAX_WHERE_NAME; ++i)
              if(race->where_name[i])
                STRFREE(race->where_name[i]);
            DISPOSE(race);
            return FALSE;
          }
          for(int existing = 0; existing < MAX_RACE; ++existing)
            if(race_table[existing] && VLD_STR(race_table[existing]->race_name)
               && !str_cmp(race_table[existing]->race_name, race_name))
            {
              bug("Load_race_file: duplicate race name %s", race_name);
              if(race_name) STRFREE(race_name);
              for(i = 0; i < MAX_WHERE_NAME; ++i)
                if(race->where_name[i]) STRFREE(race->where_name[i]);
              DISPOSE(race);
              return FALSE;
            }
          if(race_table[ra])
          {
            bug("Load_race_file: duplicate race ID %d in %s", ra, fname);
            if(race_name) STRFREE(race_name);
            for(i = 0; i < MAX_WHERE_NAME; ++i)
              if(race->where_name[i]) STRFREE(race->where_name[i]);
            DISPOSE(race);
            return FALSE;
          }
          for(int sn = 0; sn < top_sn; ++sn)
            if(pending[sn].present && !set_skill_assignment(skill_table[sn], ASSIGN_RACE, ra,
                                                           pending[sn].level, pending[sn].adept, &pending[sn].grant))
            {
              bug("Load_race_file: failed to publish skill assignments for %s", fname);
              for(int rollback = 0; rollback < sn; ++rollback)
                if(pending[rollback].present)
                  remove_skill_assignment(skill_table[rollback], ASSIGN_RACE, ra);
              if(race_name) STRFREE(race_name);
              for(i = 0; i < MAX_WHERE_NAME; ++i)
                if(race->where_name[i]) STRFREE(race->where_name[i]);
              DISPOSE(race);
              return FALSE;
            }
          race_table[ra] = race;
          MAX_PC_RACE = UMAX(MAX_PC_RACE, ra + 1);
          if(race_name)
            STRFREE(race_name);
          return TRUE;
        }
        KEY("Exp_Mult", race->exp_multiplier, fread_number(fp));
        break;

      case 'F':
        KEY("Flags", race->flags, fread_bitvector(fp));
        break;

      case 'H':
        KEY("Height", race->height, fread_number(fp));
        KEY("Hit", race->hit, fread_number(fp));
        KEY("HP_Regen", race->hp_regen, fread_number(fp));
        KEY("Hunger_Mod", race->hunger_mod, fread_number(fp));
        break;

      case 'L':
        KEY("Language", race->language, fread_number(fp));
        break;

      case 'M':
        KEY("Mana", race->mana, fread_number(fp));
        KEY("Mana_Regen", race->mana_regen, fread_number(fp));
        KEY("Min_Align", race->minalign, fread_number(fp));
        KEY("Max_Align", race->maxalign, fread_number(fp));
        break;

      case 'N':
        KEY("Name", race_name, fread_string(fp));
        break;

      case 'R':
        if(!str_cmp(word, "Race"))
        {
          int owner;
          if(!read_assignment_owner(fp, ASSIGN_RACE, owner) || (ra >= 0 && owner != ra))
            invalid = true;
          else
            ra = owner;
          fMatch = TRUE;
          break;
        }
        KEY("Race_Recall", race->race_recall, fread_number(fp));
        KEY("Resist", race->resist, fread_number(fp));
        break;

      case 'S':
        KEY("SDbonus", race->sdbonus, fread_number(fp));
        KEY("Suscept", race->suscept, fread_number(fp));
        if(!str_cmp(word, "Skill"))
        {
          char name[MIL];
          SkillAssignment assignment;
          if(!read_definition_assignment(fp, name, sizeof(name), assignment) || ra < 0)
            invalid = true;
          else
          {
            int sn = skill_lookup(name);
            if(!IS_VALID_SN(sn))
            {
              bug("load_race_file: Skill %s unknown", name);
              invalid = true;
            }
            else if(pending[sn].present && (has_explicit_skill_grant(pending[sn].grant) || has_explicit_skill_grant(assignment.grant)))
              invalid = true;
            else
              pending[sn] = assignment;
          }
          fMatch = TRUE;
          break;
        }
        break;

      case 'T':
        KEY("Thirst_Mod", race->thirst_mod, fread_number(fp));
        break;

      case 'W':
        KEY("Weight", race->weight, fread_number(fp));
        if(!str_cmp(word, "WhereName"))
        {
          if(ra < 0 || ra >= MAX_RACE)
          {
            bug("load_race_file: Title -- race bad/not found (%d)", ra);
            fread_flagstring(fp);
            fread_flagstring(fp);
          }
          else if(wear < MAX_WHERE_NAME)
          {
            if(VLD_STR(race->where_name[wear]))
              STRFREE(race->where_name[wear]);
            race->where_name[wear] = fread_string(fp);
            ++wear;
          }
          else
            bug("%s", "load_race_file: Too many where_names");
          fMatch = TRUE;
          break;
        }
        break;
    }

    if(race_name != NULL)
      snprintf(race->race_name, 16, "%-.16s", race_name);

    if(!fMatch)
    {
      bug("load_race_file: no match: %s", word);
      fread_to_eol(fp);
    }
  }
  return FALSE;
}

void do_races(CHAR_DATA *ch, char *argument)
{
  int                     iRace = 0;
  int                     counter = 0;

  if(!IS_IMMORTAL(ch))
    counter = 1;
  send_to_pager("\r\n", ch);
  for(iRace = 0; iRace < MAX_PC_RACE; iRace++)
  {
    if(!valid_race_id(iRace))
      continue;
    pager_printf(ch, "&g[&G%2d&g]&W %-10s", IS_IMMORTAL(ch) ? iRace : counter, race_table[iRace]->race_name);
    if(IS_IMMORTAL(ch))
      pager_printf(ch, "%-1s &gMultiplier:&W %-5d &gHit: &W%-3d &gMana: &W%-3d", "", race_table[iRace]->exp_multiplier, race_table[iRace]->hit, race_table[iRace]->mana);
    pager_printf(ch, "\r\n");
    counter++;
  }
  return;
}

void update_racelist(void)
{
  char                    racelist[256];
  int                     i;
  FILE                   *fpList;

  snprintf(racelist, 256, "%s%s", RACEDIR, RACE_LIST);
  if((fpList = FileOpen(racelist, "w")) == NULL)
  {
    bug("%s", "Error opening racelist.");
    return;
  }
  for(i = 0; i < MAX_PC_RACE; i++)
    if(valid_race_id(i)) fprintf(fpList, "%s.race\n", race_table[i]->race_name);
  fprintf(fpList, "%s", "$\n");
  FileClose(fpList);
  return;
}

/* Modified by Samson to allow setting language by name - 8-6-98 */
void do_setrace(CHAR_DATA *ch, char *argument)
{
  struct race_type       *race;
  char                    buf[MSL], arg1[MIL], arg2[MIL], arg3[MIL];
  int                     value, v2, ra;

  set_char_color(AT_PLAIN, ch);

  smash_tilde(argument);
  argument = one_argument(argument, arg1);
  argument = one_argument(argument, arg2);
  if(arg1[0] == '\0' || arg2[0] == '\0')
  {
    send_to_char("Syntax: setrace <race> <field> <value>\r\n", ch);
    send_to_char("Syntax: setrace <race> create\r\n", ch);
    send_to_char("Syntax: setrace <race> save\r\n", ch);
    send_to_char("\r\nField being one of:\r\n", ch);
    send_to_char("  name strplus dexplus wisplus\r\n", ch);
    send_to_char("  intplus conplus chaplus lckplus hit\r\n", ch);
    send_to_char("  mana affected resist suscept language\r\n", ch);
    send_to_char("  attack defense alignment acplus\r\n", ch);
    send_to_char("  minalign maxalign height weight\r\n", ch);
    send_to_char("  hungermod thirstmod expmultiplier\r\n", ch);
    send_to_char("  saving_poison_death saving_wand\r\n", ch);
    send_to_char("  saving_para_petri saving_breath\r\n", ch);
    send_to_char("  saving_spell_staff\r\n", ch);
    send_to_char("  mana_regen hp_regen sdbonus\r\n", ch);
    send_to_char("  flags\r\n", ch);
    return;
  }
  if(is_number(arg1) && (ra = atoi(arg1)) >= 0 && ra < MAX_RACE)
    race = race_table[ra];
  else
  {
    race = NULL;
    for(ra = 0; ra < MAX_RACE; ra++)
    {
      if(!valid_race_id(ra))
        continue;

      if(!str_cmp(race_table[ra]->race_name, arg1))
      {
        race = race_table[ra];
        break;
      }
    }
  }

  if(!valid_race_id(ra)) race = NULL;
  if(!str_cmp(arg2, "create") && race)
  {
    send_to_char("That race already exists!\r\n", ch);
    return;
  }
  else if(!race && str_cmp(arg2, "create"))
  {
    send_to_char("No such race.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "create"))
  {
    if(MAX_PC_RACE >= MAX_RACE)
    {
      send_to_char("You need to up MAX_RACE in mud.h and make clean.\r\n", ch);
      return;
    }
    ra = MAX_PC_RACE;
    if((create_new_race(ra, arg1)) == FALSE)
    {
      send_to_char("Couldn't create a new race.\r\n", ch);
      return;
    }
    write_race_file(ra);
    MAX_PC_RACE++;
    update_racelist();
    send_to_char("New race created.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "save"))
  {
    write_race_file(ra);
    send_to_char("Saved.\r\n", ch);
    return;
  }

  if(!VLD_STR(argument))
  {
    send_to_char("You must specify an argument.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "name"))
  {
    if(!registry_name_available(true, ra, argument))
    {
      send_to_char("Invalid, duplicate or referenced identity. Update definitions offline.\r\n", ch);
      return;
    }
    snprintf(buf, MSL, "%s%s.race", RACEDIR, race->race_name);
    char previous[sizeof(race->race_name)];
    memcpy(previous, race->race_name, sizeof(previous));
    snprintf(race->race_name, 16, "%-.16s", capitalize(argument));
    if(!try_write_race_file(ra))
    {
      memcpy(race->race_name, previous, sizeof(previous));
      send_to_char("Race not saved; original retained.\r\n", ch);
      return;
    }
    unlink(buf);
    update_racelist();
    send_to_char("Race name set.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "flags"))
  {
    value = get_raceflag(argument);

    if(value < 0 || value >= MAX_BITS)
      ch_printf(ch, "Unknown flag: %s\r\n", argument);
    else
    {
      xTOGGLE_BIT(race->flags, value);
      send_to_char("Done.\r\n", ch);
    }

    return;
  }

  if(!str_cmp(arg2, "sdbonus"))
    race->sdbonus = (short)atoi(argument);
  else if(!str_cmp(arg2, "basestr"))
    race->base_str = (short)atoi(argument);
  else if(!str_cmp(arg2, "basedex"))
    race->base_dex = (short)atoi(argument);
  else if(!str_cmp(arg2, "basewis"))
    race->base_wis = (short)atoi(argument);
  else if(!str_cmp(arg2, "baseint"))
    race->base_int = (short)atoi(argument);
  else if(!str_cmp(arg2, "basecon"))
    race->base_con = (short)atoi(argument);
  else if(!str_cmp(arg2, "basecha"))
    race->base_cha = (short)atoi(argument);
  else if(!str_cmp(arg2, "baselck"))
    race->base_lck = (short)atoi(argument);
  else if(!str_cmp(arg2, "hit"))
    race->hit = (short)atoi(argument);
  else if(!str_cmp(arg2, "mana"))
    race->mana = (short)atoi(argument);
  else if(!str_cmp(arg2, "affected"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Usage: setrace <race> affected <flag> [flag]...\r\n", ch);
      return;
    }
    while(VLD_STR(argument))
    {
      argument = one_argument(argument, arg3);
      value = get_aflag(arg3);
      if(value < 0 || value >= MAX_BITS)
        ch_printf(ch, "Unknown flag: %s\r\n", arg3);
      else
        xTOGGLE_BIT(race->affected, value);
    }
  }
  else if(!str_cmp(arg2, "resist"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Usage: setrace <race> resist <flag> [flag]...\r\n", ch);
      return;
    }
    while(VLD_STR(argument))
    {
      argument = one_argument(argument, arg3);
      value = get_risflag(arg3);
      if(value < 0 || value > 31)
        ch_printf(ch, "Unknown flag: %s\r\n", arg3);
      else
        TOGGLE_BIT(race->resist, 1U << value);
    }
  }
  else if(!str_cmp(arg2, "suscept"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Usage: setrace <race> suscept <flag> [flag]...\r\n", ch);
      return;
    }
    while(VLD_STR(argument))
    {
      argument = one_argument(argument, arg3);
      value = get_risflag(arg3);
      if(value < 0 || value > 31)
        ch_printf(ch, "Unknown flag: %s\r\n", arg3);
      else
        TOGGLE_BIT(race->suscept, 1U << value);
    }
  }
  else if(!str_cmp(arg2, "language"))
  {
    argument = one_argument(argument, arg3);
    value = get_langflag(arg3);
    if(value == LANG_UNKNOWN)
    {
      ch_printf(ch, "Unknown language: %s\r\n", arg3);
      return;
    }
    else
    {
      if(!(value &= VALID_LANGS))
        ch_printf(ch, "Player races may not speak %s.\r\n", arg3);
    }
    v2 = get_langnum(arg3);
    if(v2 < 0 || v2 >= INTBITS)
      ch_printf(ch, "Unknown language: %s\r\n", arg3);
    else
      TOGGLE_BIT(race->language, 1U << v2);
  }
  else if(!str_cmp(arg2, "acplus"))
    race->ac_plus = atoi(argument);
  else if(!str_cmp(arg2, "alignment"))
    race->alignment = atoi(argument);
  else if(!str_cmp(arg2, "defense"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Usage: setrace <race> defense <flag> [flag]...\r\n", ch);
      return;
    }
    while(VLD_STR(argument))
    {
      argument = one_argument(argument, arg3);
      value = get_defenseflag(arg3);
      if(value < 0 || value >= MAX_BITS)
        ch_printf(ch, "Unknown flag: %s\r\n", arg3);
      else
        xTOGGLE_BIT(race->defenses, value);
    }
  }
  else if(!str_cmp(arg2, "attack"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Usage: setrace <race> attack <flag> [flag]...\r\n", ch);
      return;
    }
    while(VLD_STR(argument))
    {
      argument = one_argument(argument, arg3);
      value = get_attackflag(arg3);
      if(value < 0 || value >= MAX_BITS)
        ch_printf(ch, "Unknown flag: %s\r\n", arg3);
      else
        xTOGGLE_BIT(race->attacks, value);
    }
  }
  else if(!str_cmp(arg2, "minalign"))
    race->minalign = atoi(argument);
  else if(!str_cmp(arg2, "maxalign"))
    race->maxalign = atoi(argument);
  else if(!str_cmp(arg2, "height"))
    race->height = atoi(argument);
  else if(!str_cmp(arg2, "weight"))
    race->weight = atoi(argument);
  else if(!str_cmp(arg2, "thirstmod"))
    race->thirst_mod = atoi(argument);
  else if(!str_cmp(arg2, "hungermod"))
    race->hunger_mod = atoi(argument);
  else if(!str_cmp(arg2, "maxalign"))
    race->maxalign = atoi(argument);
  else if(!str_cmp(arg2, "expmultiplier"))
    race->exp_multiplier = atoi(argument);
  else if(!str_cmp(arg2, "saving_poison_death"))
    race->saving_poison_death = atoi(argument);
  else if(!str_cmp(arg2, "saving_wand"))
    race->saving_wand = atoi(argument);
  else if(!str_cmp(arg2, "saving_para_petri"))
    race->saving_para_petri = atoi(argument);
  else if(!str_cmp(arg2, "saving_breath"))
    race->saving_breath = atoi(argument);
  else if(!str_cmp(arg2, "saving_spell_staff"))
    race->saving_spell_staff = atoi(argument);
  else if(!str_cmp(arg2, "mana_regen"))
    race->mana_regen = atoi(argument);
  else if(!str_cmp(arg2, "hp_regen"))
    race->hp_regen = atoi(argument);
#ifdef NEW_RACE_STUFF
  else if(!str_cmp(arg2, "carry_weight"))
    race->acplus = atoi(argument);
  else if(!str_cmp(arg2, "carry_number"))
    race->acplus = atoi(argument);
#endif
  else
  {
    do_setrace(ch, (char *)"");
    return;
  }
  write_race_file(ra);
  ch_printf(ch, "Updated %s on race %s[%d].\r\n", arg2, (race_table[ra] && VLD_STR(race_table[ra]->race_name)) ? race_table[ra]->race_name : "(Unknown)", ra);
  return;
}

void do_showrace(CHAR_DATA *ch, char *argument)
{
  char                    arg1[MIL];
  struct race_type       *race;
  int                     ra;

  set_pager_color(AT_PLAIN, ch);
  argument = one_argument(argument, arg1);
  if(!VLD_STR(arg1))
  {
    do_races(ch, (char *)"");
    return;
  }
  if(is_number(arg1) && (ra = atoi(arg1)) >= 0 && ra < MAX_RACE)
    race = race_table[ra];
  else
  {
    race = NULL;
    for(ra = 0; ra < MAX_RACE; ra++)
      if(valid_race_id(ra) && !str_cmp(race_table[ra]->race_name, arg1))
      {
        race = race_table[ra];
        break;
      }
  }
  if(!race || !valid_race_id(ra))
  {
    send_to_char("No such race.\r\n", ch);
    return;
  }
  if(xIS_SET(race->flags, RACE_ADVANCED))
    ch_printf(ch, "ADVANCED RACE: %s\r\n", race->race_name);
  else
    ch_printf(ch, "RACE: %s\r\n", race->race_name);

  ch_printf(ch, "Base: Str: %-3d Dex: %-3d Wis: %-3d Int: %-3d\r\n", race->base_str, race->base_dex, race->base_wis, race->base_int);
  ch_printf(ch, "      Con: %-3d Cha: %-3d Lck: %-3d\r\n", race->base_con, race->base_cha, race->base_lck);

  ch_printf(ch, "Hit Pts:  %-3d\tMana: %-3d\tAlign: %-4d\tAC: %-d\r\n", race->hit, race->mana, race->alignment, race->ac_plus);
  ch_printf(ch, "Min Align: %d\tMax Align: %-d\t\tXP Mult: %-d%%\r\n", race->minalign, race->maxalign, race->exp_multiplier);
  ch_printf(ch, "Height: %3d in.\t\tWeight: %4d lbs.\tHungerMod: %d\tThirstMod: %d\r\n", race->height, race->weight, race->hunger_mod, race->thirst_mod);
  ch_printf(ch, "SDBonus: %d\r\n", race->sdbonus);
  send_to_char("Affected by: ", ch);
  send_to_char(!xIS_EMPTY(race->affected) ? ext_flag_string(&race->affected, a_flags) : "Nothing", ch);
  send_to_char("\r\n", ch);
  send_to_char("Resistant to: ", ch);
  send_to_char(flag_string(race->resist, ris_flags), ch);
  send_to_char("\r\n", ch);
  send_to_char("Susceptible to: ", ch);
  send_to_char(flag_string(race->suscept, ris_flags), ch);
  send_to_char("\r\n", ch);
  ch_printf(ch, "Saves: (P/D) %d (W) %d (P/P) %d (B) %d (S/S) %d\r\n", race->saving_poison_death, race->saving_wand, race->saving_para_petri, race->saving_breath, race->saving_spell_staff);
  send_to_char("Innate Attacks: ", ch);
  send_to_char(ext_flag_string(&race->attacks, attack_flags), ch);
  send_to_char("\r\n", ch);
  send_to_char("Innate Defenses: ", ch);
  send_to_char(ext_flag_string(&race->defenses, defense_flags), ch);
  send_to_char("\r\n", ch);
  ch_printf(ch, "Spoken Language: %s", flag_string(race->language, lang_names));
  send_to_char("\r\n", ch);
  ch_printf(ch, "Race flags: %s\r\n", ext_flag_string(&race->flags, raceflags));
  send_to_char("\r\n", ch);
  return;
}

int get_raceflag(char *flag)
{
  unsigned int            x;

  for(x = 0; x < (sizeof(raceflags) / sizeof(raceflags[0])); x++)
    if(!str_cmp(flag, raceflags[x]))
      return x;
  return -1;
}

/*
int get_adv_class(int race)
{
  int x;

  for(x=0;x<MAX_CLASS;x++)
    if(race_table[race] && class_table[x] && !str_cmp(race_table[race]->race_name, class_table[x]->who_name))
      return x;

  return -1;
}
*/
