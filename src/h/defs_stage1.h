/****************************************************************************
 * defs_stage1.h -- Minimal definition structures for Stage 1 vertical slice.
 *
 * Contains only what's needed for Human race + Warrior class + their grants.
 * No trait/capability system, no full persistence, no gameplay integration.
 ****************************************************************************/
#if !defined(DEFS_STAGE1_H)
#define DEFS_STAGE1_H

#include <stddef.h>
#include <stdbool.h>
#include "h/registry.h"
#include "h/toml_simple.h"

/* Maximum lengths */
#define MAX_ID_LEN        64
#define MAX_NAME_LEN      64
#define MAX_DESC_LEN      256
#define MAX_GRANTS        32
#define MAX_SKILLS        16

/* Grant source types */
typedef enum
{
    GRANT_SOURCE_RACE = 0,
    GRANT_SOURCE_CLASS,
    GRANT_SOURCE_TRAIT,
    GRANT_SOURCE_ITEM,
    GRANT_SOURCE_QUEST
} grant_source_e;

/* Grant entry - what a race/class grants */
typedef struct grant_entry_t
{
    char skill_id[MAX_ID_LEN];      /* Stable ID of the skill */
    int level;                      /* Level at which grant becomes available */
    int max_proficiency;            /* Proficiency ceiling (0-100) */
    grant_source_e source_type;     /* RACE, CLASS, etc. */
    char source_id[MAX_ID_LEN];     /* e.g., "human", "warrior" */
} grant_entry_t;

/* Race definition */
typedef struct race_def_t
{
    char id[MAX_ID_LEN];            /* Stable ID: "human" */
    char name[MAX_NAME_LEN];        /* Display name: "Human" */
    char description[MAX_DESC_LEN];

    /* Attribute modifiers */
    int str_mod;
    int int_mod;
    int wis_mod;
    int dex_mod;
    int con_mod;
    int cha_mod;
    int lck_mod;

    /* Vital modifiers */
    int hit_bonus;
    int mana_bonus;

    /* Resistances/susceptibilities (bitvectors, simplified to int for Stage 1) */
    int resist;
    int suscept;

    /* Languages (bitvector) */
    int language;

    /* Alignment */
    int alignment;
    int min_align;
    int max_align;

    /* Experience multiplier (percentage) */
    int exp_multiplier;

    /* Flags */
    bool advanced;

    /* Grants from this race */
    grant_entry_t grants[MAX_GRANTS];
    size_t grant_count;

} race_def_t;

/* Class definition */
typedef struct class_def_t
{
    char id[MAX_ID_LEN];            /* Stable ID: "warrior" */
    char name[MAX_NAME_LEN];        /* Display name: "Warrior" */
    char description[MAX_DESC_LEN];

    /* Category: PLAYER, NPC, FORM */
    char category[16];

    /* Attribute preferences */
    char attr_prime[16];
    char attr_second[16];
    char attr_deficient[16];

    /* Restrictions */
    char disallowed_races[MAX_GRANTS][MAX_ID_LEN];
    size_t disallowed_race_count;
    char disallowed_combos[MAX_GRANTS][MAX_ID_LEN];
    size_t disallowed_combo_count;

    /* Progression */
    int thac0_00;
    int thac0_32;
    int hp_min;
    int hp_max;
    int mana_min;
    int mana_max;
    int move_min;
    int move_max;
    int exp_base;
    int craft_base;
    int skill_adept_default;
    bool starting;

    /* Grants from this class */
    grant_entry_t grants[MAX_GRANTS];
    size_t grant_count;

} class_def_t;

/* Skill definition */
typedef struct skill_def_t
{
    char id[MAX_ID_LEN];            /* Stable ID: "bash" */
    char name[MAX_NAME_LEN];        /* Display name: "bash" */
    char type[16];                  /* "spell", "skill", "weapon", "tongue", "ability", "song" */

    /* Gameplay */
    char target[32];
    char min_position[32];
    int min_mana;
    int beats;
    int range;
    char saves[32];
    int difficulty;
    int slot;

    /* Messages (simplified - just pointers to strings) */
    char *hit_char;
    char *hit_vict;
    char *hit_room;
    char *miss_char;
    char *miss_vict;
    char *miss_room;
    char *die_char;
    char *die_vict;
    char *die_room;

    /* Components */
    bool verbal;
    bool somatic;
    char material[64];

    /* Practice */
    bool practiceable;
    char teachers[MAX_GRANTS][MAX_ID_LEN];
    size_t teacher_count;

} skill_def_t;

/* Resolved grant info for a skill (computed at load) */
typedef struct grant_info_t
{
    int available_level;        /* Earliest level grant becomes available */
    int max_proficiency;        /* Highest proficiency ceiling */
    bool currently_available;   /* Character level >= available_level */
    char source_race[MAX_ID_LEN];
    char source_class[MAX_ID_LEN];
} grant_info_t;

/* Function to create race_def from TOML */
race_def_t *race_def_from_toml(const toml_table_t *table);

/* Function to create class_def from TOML */
class_def_t *class_def_from_toml(const toml_table_t *table);

/* Function to create skill_def from TOML */
skill_def_t *skill_def_from_toml(const toml_table_t *table);

/* Free functions */
void race_def_free(race_def_t *def);
void class_def_free(class_def_t *def);
void skill_def_free(skill_def_t *def);

/* Registry wrapper types */
typedef REGISTRY race_registry_t;
typedef REGISTRY class_registry_t;
typedef REGISTRY skill_registry_t;

/* Wrapper functions */
race_registry_t *race_registry_create(void);
reg_status race_registry_add(race_registry_t *reg, const char *id, race_def_t *def);
race_def_t *race_registry_find(race_registry_t *reg, const char *id);
void race_registry_destroy(race_registry_t *reg);

class_registry_t *class_registry_create(void);
reg_status class_registry_add(class_registry_t *reg, const char *id, class_def_t *def);
class_def_t *class_registry_find(class_registry_t *reg, const char *id);
void class_registry_destroy(class_registry_t *reg);

skill_registry_t *skill_registry_create(void);
reg_status skill_registry_add(skill_registry_t *reg, const char *id, skill_def_t *def);
skill_def_t *skill_registry_find(skill_registry_t *reg, const char *id);
void skill_registry_destroy(skill_registry_t *reg);

/* Grant resolution */
typedef struct grant_cache_t
{
    grant_info_t *entries;   /* Indexed by skill registry index */
    size_t count;            /* Number of skills in cache */
} grant_cache_t;

/* Build grant cache from race + class */
grant_cache_t *grant_cache_build(race_registry_t *race_reg, class_registry_t *class_reg,
                                  skill_registry_t *skill_reg,
                                  const char *race_id, const char *class_id);

/* Free grant cache */
void grant_cache_free(grant_cache_t *cache);

/* Lookup grant info by skill ID */
const grant_info_t *grant_cache_lookup(grant_cache_t *cache, skill_registry_t *skill_reg, const char *skill_id);

/* Lookup grant info by skill registry index */
const grant_info_t *grant_cache_lookup_index(grant_cache_t *cache, size_t skill_index);

#endif /* DEFS_STAGE1_H */
