/****************************************************************************
 * defs_stage1.c -- Implementation of Stage 1 definition structures.
 ****************************************************************************/
#include "h/defs_stage1.h"
#include "h/toml_simple.h"
#include "h/registry.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Helper to copy string safely */
static void str_copy(char *dest, const char *src, size_t dest_size)
{
    if (!src) { dest[0] = '\0'; return; }
    strncpy(dest, src, dest_size - 1);
    dest[dest_size - 1] = '\0';
}

/* Helper to get string from inline table */
static const char *inline_get_string(const toml_inline_table_t *t, const char *key, const char *def)
{
    const char *v = toml_inline_table_get_string(t, key);
    return v ? v : def;
}

static long inline_get_integer(const toml_inline_table_t *t, const char *key, long def)
{
    const toml_value_t *v = toml_inline_table_get(t, key);
    return (v && v->type == TOML_INTEGER) ? v->data.integer_val : def;
}

static bool inline_get_boolean(const toml_inline_table_t *t, const char *key, bool def)
{
    const toml_value_t *v = toml_inline_table_get(t, key);
    return (v && v->type == TOML_BOOLEAN) ? v->data.boolean_val : def;
}

/* Parse grants from grants array of inline tables */
static size_t parse_grants(const toml_table_t *root, grant_entry_t *grants, size_t max_grants,
                           grant_source_e source_type, const char *source_id)
{
    const toml_array_t *arr = toml_get_array(root, "grants");
    if (!arr) return 0;
    
    size_t count = 0;
    for (size_t i = 0; i < arr->count && count < max_grants; i++)
    {
        const toml_value_t *v = &arr->values[i];
        if (v->type != TOML_INLINE_TABLE) continue;
        
        const toml_inline_table_t *gt = &v->data.inline_table_val;
        grant_entry_t *g = &grants[count];

        const char *skill_id = inline_get_string(gt, "skill_id", NULL);
        if (!skill_id) continue;

        str_copy(g->skill_id, skill_id, MAX_ID_LEN);
        g->level = (int)inline_get_integer(gt, "level", 1);
        g->max_proficiency = (int)inline_get_integer(gt, "max_proficiency", 95);
        g->source_type = source_type;
        str_copy(g->source_id, source_id, MAX_ID_LEN);

        count++;
    }
    return count;
}

/* Create race_def from TOML */
race_def_t *race_def_from_toml(const toml_table_t *table)
{
    race_def_t *def = calloc(1, sizeof(race_def_t));
    if (!def) return NULL;

    str_copy(def->id, toml_get_string(table, "id"), MAX_ID_LEN);
    str_copy(def->name, toml_get_string(table, "name"), MAX_NAME_LEN);
    str_copy(def->description, toml_get_string(table, "description"), MAX_DESC_LEN);

    def->str_mod = (int)toml_get_integer_def(table, "str_mod", 0);
    def->int_mod = (int)toml_get_integer_def(table, "int_mod", 0);
    def->wis_mod = (int)toml_get_integer_def(table, "wis_mod", 0);
    def->dex_mod = (int)toml_get_integer_def(table, "dex_mod", 0);
    def->con_mod = (int)toml_get_integer_def(table, "con_mod", 0);
    def->cha_mod = (int)toml_get_integer_def(table, "cha_mod", 0);
    def->lck_mod = (int)toml_get_integer_def(table, "lck_mod", 0);

    def->hit_bonus = (int)toml_get_integer_def(table, "hit_bonus", 0);
    def->mana_bonus = (int)toml_get_integer_def(table, "mana_bonus", 0);

    def->resist = (int)toml_get_integer_def(table, "resist", 0);
    def->suscept = (int)toml_get_integer_def(table, "suscept", 0);
    def->language = (int)toml_get_integer_def(table, "language", 0);

    def->alignment = (int)toml_get_integer_def(table, "alignment", 0);
    def->min_align = (int)toml_get_integer_def(table, "min_align", -1000);
    def->max_align = (int)toml_get_integer_def(table, "max_align", 1000);

    def->exp_multiplier = (int)toml_get_integer_def(table, "exp_multiplier", 100);
    def->advanced = toml_get_boolean_def(table, "advanced", false);

    def->grant_count = parse_grants(table, def->grants, MAX_GRANTS,
                                     GRANT_SOURCE_RACE, def->id);

    return def;
}

/* Create class_def from TOML */
class_def_t *class_def_from_toml(const toml_table_t *table)
{
    class_def_t *def = calloc(1, sizeof(class_def_t));
    if (!def) return NULL;

    str_copy(def->id, toml_get_string(table, "id"), MAX_ID_LEN);
    str_copy(def->name, toml_get_string(table, "name"), MAX_NAME_LEN);
    str_copy(def->description, toml_get_string(table, "description"), MAX_DESC_LEN);
    str_copy(def->category, toml_get_string(table, "class_category"), MAX_ID_LEN);

    str_copy(def->attr_prime, toml_get_string(table, "attr_prime"), 16);
    str_copy(def->attr_second, toml_get_string(table, "attr_second"), 16);
    str_copy(def->attr_deficient, toml_get_string(table, "attr_deficient"), 16);

    /* Restrictions - simplified for Stage 1 */
    def->disallowed_race_count = 0;
    def->disallowed_combo_count = 0;

    def->thac0_00 = (int)toml_get_integer_def(table, "thac0_00", 20);
    def->thac0_32 = (int)toml_get_integer_def(table, "thac0_32", 0);
    def->hp_min = (int)toml_get_integer_def(table, "hp_min", 1);
    def->hp_max = (int)toml_get_integer_def(table, "hp_max", 10);
    def->mana_min = (int)toml_get_integer_def(table, "mana_min", 0);
    def->mana_max = (int)toml_get_integer_def(table, "mana_max", 5);
    def->move_min = (int)toml_get_integer_def(table, "move_min", 5);
    def->move_max = (int)toml_get_integer_def(table, "move_max", 10);
    def->exp_base = (int)toml_get_integer_def(table, "exp_base", 1000);
    def->craft_base = (int)toml_get_integer_def(table, "craft_base", 0);
    def->skill_adept_default = (int)toml_get_integer_def(table, "skill_adept_default", 95);
    def->starting = toml_get_boolean_def(table, "starting", false);

    def->grant_count = parse_grants(table, def->grants, MAX_GRANTS,
                                     GRANT_SOURCE_CLASS, def->id);

    return def;
}

/* Create skill_def from TOML */
skill_def_t *skill_def_from_toml(const toml_table_t *table)
{
    skill_def_t *def = calloc(1, sizeof(skill_def_t));
    if (!def) return NULL;

    str_copy(def->id, toml_get_string(table, "id"), MAX_ID_LEN);
    str_copy(def->name, toml_get_string(table, "name"), MAX_NAME_LEN);
    str_copy(def->type, toml_get_string(table, "type"), 16);

    str_copy(def->target, toml_get_string(table, "target"), 32);
    str_copy(def->min_position, toml_get_string(table, "min_position"), 32);
    def->min_mana = (int)toml_get_integer_def(table, "min_mana", 0);
    def->beats = (int)toml_get_integer_def(table, "beats", 1);
    def->range = (int)toml_get_integer_def(table, "range", 0);
    str_copy(def->saves, toml_get_string(table, "saves"), 32);
    def->difficulty = (int)toml_get_integer_def(table, "difficulty", 1);
    def->slot = (int)toml_get_integer_def(table, "slot", 0);

    /* Messages - allocate copies */
    def->hit_char = toml_get_string(table, "hit_char") ? strdup(toml_get_string(table, "hit_char")) : NULL;
    def->hit_vict = toml_get_string(table, "hit_vict") ? strdup(toml_get_string(table, "hit_vict")) : NULL;
    def->hit_room = toml_get_string(table, "hit_room") ? strdup(toml_get_string(table, "hit_room")) : NULL;
    def->miss_char = toml_get_string(table, "miss_char") ? strdup(toml_get_string(table, "miss_char")) : NULL;
    def->miss_vict = toml_get_string(table, "miss_vict") ? strdup(toml_get_string(table, "miss_vict")) : NULL;
    def->miss_room = toml_get_string(table, "miss_room") ? strdup(toml_get_string(table, "miss_room")) : NULL;
    def->die_char = toml_get_string(table, "die_char") ? strdup(toml_get_string(table, "die_char")) : NULL;
    def->die_vict = toml_get_string(table, "die_vict") ? strdup(toml_get_string(table, "die_vict")) : NULL;
    def->die_room = toml_get_string(table, "die_room") ? strdup(toml_get_string(table, "die_room")) : NULL;

    def->verbal = toml_get_boolean_def(table, "verbal", false);
    def->somatic = toml_get_boolean_def(table, "somatic", false);
    str_copy(def->material, toml_get_string(table, "material"), 64);

    def->practiceable = toml_get_boolean_def(table, "practiceable", true);

    /* Teachers array */
    const toml_array_t *teachers = toml_get_array(table, "teachers");
    if (teachers)
    {
        for (size_t i = 0; i < teachers->count && def->teacher_count < MAX_GRANTS; i++)
        {
            const char *t = toml_array_get_string(teachers, i);
            if (t) str_copy(def->teachers[def->teacher_count++], t, MAX_ID_LEN);
        }
    }

    return def;
}

/* Free functions */
void race_def_free(race_def_t *def)
{
    if (!def) return;
    free(def);
}

void class_def_free(class_def_t *def)
{
    if (!def) return;
    free(def);
}

void skill_def_free(skill_def_t *def)
{
    if (!def) return;
    free(def->hit_char);
    free(def->hit_vict);
    free(def->hit_room);
    free(def->miss_char);
    free(def->miss_vict);
    free(def->miss_room);
    free(def->die_char);
    free(def->die_vict);
    free(def->die_room);
    free(def);
}

/* Registry wrapper implementations */
race_registry_t *race_registry_create(void)
{
    race_registry_t *reg = NULL;
    registry_create((REGISTRY **)&reg);
    return reg;
}

reg_status race_registry_add(race_registry_t *reg, const char *id, race_def_t *def)
{
    return registry_add((REGISTRY *)reg, id, def);
}

race_def_t *race_registry_find(race_registry_t *reg, const char *id)
{
    REGISTRY_ENTRY *e = registry_find((REGISTRY *)reg, id);
    return e ? (race_def_t *)registry_entry_payload(e) : NULL;
}

void race_registry_destroy(race_registry_t *reg)
{
    if (!reg) return;
    REGISTRY *reg_base = (REGISTRY *)reg;
    for (size_t i = 0; i < registry_count((REGISTRY *)reg); ++i)
    {
        REGISTRY_ENTRY *e = registry_find_index((REGISTRY *)reg, i);
        if (e)
        {
            void *payload = registry_entry_payload(e);
            if (payload)
            {
                race_def_free((race_def_t *)payload);
            }
        }
    }
    registry_destroy((REGISTRY *)reg);
}

class_registry_t *class_registry_create(void)
{
    class_registry_t *reg = NULL;
    registry_create((REGISTRY **)&reg);
    return reg;
}

reg_status class_registry_add(class_registry_t *reg, const char *id, class_def_t *def)
{
    return registry_add((REGISTRY *)reg, id, def);
}

class_def_t *class_registry_find(class_registry_t *reg, const char *id)
{
    REGISTRY_ENTRY *e = registry_find((REGISTRY *)reg, id);
    return e ? (class_def_t *)registry_entry_payload(e) : NULL;
}

void class_registry_destroy(class_registry_t *reg)
{
    if (!reg) return;
    REGISTRY *reg_base = (REGISTRY *)reg;
    for (size_t i = 0; i < registry_count((REGISTRY *)reg); ++i)
    {
        REGISTRY_ENTRY *e = registry_find_index((REGISTRY *)reg, i);
        if (e)
        {
            void *payload = registry_entry_payload(e);
            if (payload)
            {
                class_def_free((class_def_t *)payload);
            }
        }
    }
    registry_destroy((REGISTRY *)reg);
}

skill_registry_t *skill_registry_create(void)
{
    skill_registry_t *reg = NULL;
    registry_create((REGISTRY **)&reg);
    return reg;
}

reg_status skill_registry_add(skill_registry_t *reg, const char *id, skill_def_t *def)
{
    return registry_add((REGISTRY *)reg, id, def);
}

skill_def_t *skill_registry_find(skill_registry_t *reg, const char *id)
{
    REGISTRY_ENTRY *e = registry_find((REGISTRY *)reg, id);
    return e ? (skill_def_t *)registry_entry_payload(e) : NULL;
}

void skill_registry_destroy(skill_registry_t *reg)
{
    if (!reg) return;
    REGISTRY *reg_base = (REGISTRY *)reg;
    for (size_t i = 0; i < registry_count((REGISTRY *)reg); ++i)
    {
        REGISTRY_ENTRY *e = registry_find_index((REGISTRY *)reg, i);
        if (e)
        {
            void *payload = registry_entry_payload(e);
            if (payload)
            {
                skill_def_free((skill_def_t *)payload);
            }
        }
    }
    registry_destroy((REGISTRY *)reg);
}

/* Grant cache implementation */
grant_cache_t *grant_cache_build(race_registry_t *race_reg, class_registry_t *class_reg,
                                  skill_registry_t *skill_reg,
                                  const char *race_id, const char *class_id)
{
    race_def_t *race = race_registry_find(race_reg, race_id);
    class_def_t *cls = class_registry_find(class_reg, class_id);

    if (!race || !cls) return NULL;

    size_t skill_count = registry_count((REGISTRY *)skill_reg);
    grant_cache_t *cache = calloc(1, sizeof(grant_cache_t));
    cache->entries = calloc(skill_count, sizeof(grant_info_t));
    cache->count = skill_count;

    /* Process race grants */
    for (size_t i = 0; i < race->grant_count; i++)
    {
        const grant_entry_t *g = &race->grants[i];
        REGISTRY_ENTRY *skill_entry = registry_find((REGISTRY *)skill_reg, g->skill_id);
        if (!skill_entry) continue; /* Missing skill reference */

        size_t skill_idx = registry_entry_index(skill_entry);
        grant_info_t *info = &cache->entries[skill_idx];

        if (info->max_proficiency == 0 || g->level < info->available_level)
            info->available_level = g->level;
        if (g->max_proficiency > info->max_proficiency)
            info->max_proficiency = g->max_proficiency;

        str_copy(info->source_race, race->id, MAX_ID_LEN);
    }

    /* Process class grants */
    for (size_t i = 0; i < cls->grant_count; i++)
    {
        const grant_entry_t *g = &cls->grants[i];
        REGISTRY_ENTRY *skill_entry = registry_find((REGISTRY *)skill_reg, g->skill_id);
        if (!skill_entry) continue; /* Missing skill reference */

        size_t skill_idx = registry_entry_index(skill_entry);
        grant_info_t *info = &cache->entries[skill_idx];

        if (info->max_proficiency == 0 || g->level < info->available_level)
            info->available_level = g->level;
        if (g->max_proficiency > info->max_proficiency)
            info->max_proficiency = g->max_proficiency;

        str_copy(info->source_class, cls->id, MAX_ID_LEN);
    }

    return cache;
}

void grant_cache_free(grant_cache_t *cache)
{
    if (!cache) return;
    free(cache->entries);
    free(cache);
}

const grant_info_t *grant_cache_lookup(grant_cache_t *cache, skill_registry_t *skill_reg, const char *skill_id)
{
    REGISTRY_ENTRY *e = registry_find((REGISTRY *)skill_reg, skill_id);
    if (!e) return NULL;
    size_t idx = registry_entry_index(e);
    return grant_cache_lookup_index(cache, idx);
}

const grant_info_t *grant_cache_lookup_index(grant_cache_t *cache, size_t skill_index)
{
    if (!cache || skill_index >= cache->count) return NULL;
    grant_info_t *info = &cache->entries[skill_index];
    if (info->max_proficiency == 0) return NULL; /* No grants for this skill */
    return info;
}
