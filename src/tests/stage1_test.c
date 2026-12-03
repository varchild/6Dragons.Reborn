/****************************************************************************
 * stage1_test.c -- Standalone tests for Stage 1 vertical slice.
 *
 * Compile with:
 *   cc -I. -o /tmp/stage1_test tests/stage1_test.c \
 *       src/registry.c src/toml_simple.c src/defs_stage1.c src/content_loader.c
 *
 * Run with:
 *   /tmp/stage1_test
 ****************************************************************************/
#include "h/registry.h"
#include "h/toml_simple.h"
#include "h/defs_stage1.h"
#include "h/content_loader.h"

#include <stdio.h>
#include <stdint.h>
#include <inttypes.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        printf("FAIL: %s\n", msg); \
        g_fail++; \
    } else { \
        printf("ok  : %s\n", msg); \
        g_pass++; \
    } } while(0)

#define CHECK_ST(st, expected, msg) do { \
    intmax_t actual_value = (intmax_t)(st); \
    intmax_t expected_value = (intmax_t)(expected); \
    if (actual_value != expected_value) { \
        printf("FAIL: %s (got %" PRIdMAX ", expected %" PRIdMAX ")\n", \
               msg, actual_value, expected_value); \
        g_fail++; \
    } else { \
        printf("ok  : %s\n", msg); \
        g_pass++; \
    } } while(0)

static void str_copy(char *dest, const char *src, size_t dest_size)
{
    if (!src) { dest[0] = '\0'; return; }
    strncpy(dest, src, dest_size - 1);
    dest[dest_size - 1] = '\0';
}

/* Test registry basics */
static void test_registry_basics(void)
{
    printf("Running test_registry_basics...\\n");
    REGISTRY *r = NULL;
    CHECK_ST(registry_create(&r), REG_OK, "registry_create");
    CHECK(r != NULL, "registry_create returns non-NULL");
    CHECK_ST(registry_count(r), 0, "empty registry count is 0");
    CHECK_ST(registry_finalize(r), REG_OK, "finalize empty registry");
    CHECK(registry_find(r, "human") == NULL, "lookup in empty registry returns NULL");
    registry_destroy(r);
    registry_destroy(NULL);
    printf("ok  : destroy empty + NULL-safe\n");
}

/* Test registry ID validation */
static void test_registry_ids(void)
{
    printf("Running test_registry_ids...\\n");
    CHECK(registry_id_valid("human"), "valid human");
    CHECK(registry_id_valid("shadow_knight2"), "valid shadow_knight2");
    CHECK(!registry_id_valid(""), "reject empty");
    CHECK(!registry_id_valid("Human"), "reject uppercase start");
    CHECK(!registry_id_valid("2human"), "reject digit start");
    CHECK(!registry_id_valid("hu man"), "reject space");
    CHECK(!registry_id_valid("hu-man"), "reject punctuation");
}

/* Test registry add/duplicate */
static void test_registry_add_dup(void)
{
    REGISTRY *r = NULL;
    int a = 1, b = 2;
    registry_create(&r);
    CHECK_ST(registry_add(r, "fire", &a), REG_OK, "add fire");
    CHECK_ST(registry_add(r, "fire", &b), REG_ERR_DUP, "duplicate rejected");
    CHECK_ST(registry_add(r, "Bad", &b), REG_ERR_INVAL, "invalid id rejected");
    registry_destroy(r);
}

/* Test registry lookup and index */
static void test_registry_lookup_index(void)
{
    REGISTRY *r = NULL;
    int a = 10, b = 20, c = 30;
    REGISTRY_ENTRY *e;
    registry_create(&r);
    registry_add(r, "zeta", &a);
    registry_add(r, "alpha", &b);
    registry_add(r, "mike", &c);
    CHECK(registry_find(r, "alpha") == NULL, "lookup before finalize returns NULL");
    CHECK_ST(registry_finalize(r), REG_OK, "finalize");
    e = registry_find(r, "alpha");
    CHECK(e != NULL && registry_entry_payload(e) == &b, "find alpha payload");
    CHECK_ST(registry_entry_index(e), 0, "alpha index 0 (sorted)");
    CHECK_ST(registry_entry_index(registry_find(r, "mike")), 1, "mike index 1");
    CHECK_ST(registry_entry_index(registry_find(r, "zeta")), 2, "zeta index 2");
    CHECK(registry_find(r, "missing") == NULL, "missing not found");
    CHECK(registry_find_index(r, 99) == NULL, "index out of range returns NULL");
    CHECK_ST(registry_add(r, "new", &a), REG_ERR_STATE, "add after finalize rejected");
    CHECK_ST(registry_finalize(r), REG_ERR_STATE, "double finalize rejected");
    registry_destroy(r);
}

/* Test deterministic index regardless of insertion order */
static void test_registry_determinism(void)
{
    REGISTRY *r1 = NULL, *r2 = NULL;
    const char *ids1[] = {"c", "a", "b"};
    const char *ids2[] = {"b", "c", "a"};
    int i;
    REGISTRY_ENTRY *e1, *e2;

    registry_create(&r1);
    registry_create(&r2);
    for (i = 0; i < 3; ++i) registry_add(r1, ids1[i], NULL);
    for (i = 0; i < 3; ++i) registry_add(r2, ids2[i], NULL);
    registry_finalize(r1);
    registry_finalize(r2);
    e1 = registry_find(r1, "c");
    e2 = registry_find(r2, "c");
    CHECK_ST(registry_entry_index(e1), registry_entry_index(e2), "deterministic index across insertion orders");
    registry_destroy(r1);
    registry_destroy(r2);
}

/* Test separate namespaces */
static void test_registry_namespaces(void)
{
    REGISTRY *r1 = NULL, *r2 = NULL;
    int a = 1, b = 2;
    registry_create(&r1);
    registry_create(&r2);
    CHECK_ST(registry_add(r1, "fire", &a), REG_OK, "race fire");
    CHECK_ST(registry_add(r2, "fire", &b), REG_OK, "skill fire (separate ns)");
    registry_finalize(r1);
    registry_finalize(r2);
    CHECK(registry_entry_payload(registry_find(r1, "fire")) == &a, "r1 fire payload");
    CHECK(registry_entry_payload(registry_find(r2, "fire")) == &b, "r2 fire payload");
    registry_destroy(r1);
    registry_destroy(r2);
}

/* Test growth beyond initial capacity */
static void test_registry_growth(void)
{
    REGISTRY *r = NULL;
    char id[32];
    int i, ok = 1;
    registry_create(&r);
    for (i = 0; i < 100; ++i)
    {
        snprintf(id, sizeof(id), "id%d", i);
        if (registry_add(r, id, NULL) != REG_OK) ok = 0;
    }
    CHECK(ok, "add 100 entries (growth)");
    CHECK_ST(registry_count(r), 100, "count 100");
    registry_finalize(r);
    for (i = 0, ok = 1; i < 100; ++i)
    {
        snprintf(id, sizeof(id), "id%d", i);
        if (registry_find(r, id) == NULL) ok = 0;
    }
    CHECK(ok, "all 100 findable after growth");
    registry_destroy(r);
}

/* Test TOML parsing */
static void test_toml_parse(void)
{
    const char *toml = "id = \"human\"\nname = \"Human\"\nstr_mod = 5\n[[grants]]\nskill_id = \"bash\"\nlevel = 1\nmax_proficiency = 95\nsource_type = 0\nsource_id = \"human\"\n";

    toml_parse_result_t result = toml_parse_string(toml);
    CHECK(result.success, "TOML parse success");
    CHECK(result.error_msg == NULL, "no error message");

    const char *id = toml_get_string(&result.root, "id");
    CHECK(id && strcmp(id, "human") == 0, "id parsed correctly");

    long str_mod = toml_get_integer(&result.root, "str_mod");
    CHECK(str_mod == 5, "str_mod parsed correctly");

    const toml_array_t *grants = toml_get_array(&result.root, "grants");
    CHECK(grants != NULL, "grants array exists");
    CHECK(grants->count == 1, "found 1 grant table");

    const toml_inline_table_t *gt = &grants->values[0].data.inline_table_val;
    const char *skill_id = toml_inline_table_get_string(gt, "skill_id");
    CHECK(skill_id && strcmp(skill_id, "bash") == 0, "grant skill_id parsed");

    long level = toml_inline_table_get_integer(gt, "level");
    CHECK(level == 1, "grant level parsed");

    long prof = toml_inline_table_get_integer(gt, "max_proficiency");
    CHECK(prof == 95, "grant max_proficiency parsed");

    toml_free_result(&result);
}

/* Test TOML parse error handling */
static void test_toml_error(void)
{
    const char *toml = "id = \"human\"\nname = \"Human\"\ninvalid line\n";
    toml_parse_result_t result = toml_parse_string(toml);
    CHECK(!result.success, "TOML parse fails on invalid syntax");
    CHECK(result.error_msg != NULL, "error message set");
    toml_free_result(&result);
}

/* Test race definition from TOML */
static void test_race_def(void)
{
    const char *toml = "id = \"human\"\nname = \"Human\"\nstr_mod = 2\nint_mod = 1\ngrants = [\n  { skill_id = \"bash\", level = 1, max_proficiency = 95, source_type = 0, source_id = \"human\" }\n]\n";

    toml_parse_result_t result = toml_parse_string(toml);
    CHECK(result.success, "race TOML parse success");

    race_def_t *race = race_def_from_toml(&result.root);
    CHECK(race != NULL, "race_def_from_toml returns non-NULL");
    CHECK(strcmp(race->id, "human") == 0, "race id correct");
    CHECK(strcmp(race->name, "Human") == 0, "race name correct");
    CHECK(race->str_mod == 2, "str_mod correct");
    CHECK(race->int_mod == 1, "int_mod correct");
    CHECK(race->grant_count == 1, "grant count correct");
    CHECK(strcmp(race->grants[0].skill_id, "bash") == 0, "grant skill_id correct");
    CHECK(race->grants[0].level == 1, "grant level correct");
    CHECK(race->grants[0].max_proficiency == 95, "grant max_proficiency correct");
    CHECK(race->grants[0].source_type == GRANT_SOURCE_RACE, "grant source_type correct");
    CHECK(strcmp(race->grants[0].source_id, "human") == 0, "grant source_id correct");

    race_def_free(race);
    toml_free_result(&result);
}

/* Test class definition from TOML */
static void test_class_def(void)
{
    const char *toml = "id = \"warrior\"\nname = \"Warrior\"\nclass_category = \"PLAYER\"\nthac0_00 = 18\nthac0_32 = 6\nhp_min = 87\nhp_max = 102\ngrants = [\n  { skill_id = \"bash\", level = 1, max_proficiency = 95, source_type = 1, source_id = \"warrior\" },\n  { skill_id = \"parry\", level = 3, max_proficiency = 85, source_type = 1, source_id = \"warrior\" }\n]\n";

    toml_parse_result_t result = toml_parse_string(toml);
    CHECK(result.success, "class TOML parse success");

    class_def_t *cls = class_def_from_toml(&result.root);
    CHECK(cls != NULL, "class_def_from_toml returns non-NULL");
    CHECK(strcmp(cls->id, "warrior") == 0, "class id correct");
    CHECK(strcmp(cls->name, "Warrior") == 0, "class name correct");
    CHECK(cls->thac0_00 == 18, "thac0_00 correct");
    CHECK(cls->grant_count == 2, "grant count correct");
    CHECK(strcmp(cls->grants[0].skill_id, "bash") == 0, "grant 0 skill_id correct");
    CHECK(cls->grants[0].level == 1, "grant 0 level correct");
    CHECK(strcmp(cls->grants[1].skill_id, "parry") == 0, "grant 1 skill_id correct");
    CHECK(cls->grants[1].level == 3, "grant 1 level correct");

    class_def_free(cls);
    toml_free_result(&result);
}

/* Test skill definition from TOML */
static void test_skill_def(void)
{
    const char *toml = "id = \"bash\"\nname = \"bash\"\ntype = \"skill\"\ntarget = \"char_offensive\"\nmin_mana = 0\nbeats = 2\nverbal = false\nsomatic = true\npracticeable = true\n";

    toml_parse_result_t result = toml_parse_string(toml);
    CHECK(result.success, "skill TOML parse success");

    skill_def_t *skill = skill_def_from_toml(&result.root);
    CHECK(skill != NULL, "skill_def_from_toml returns non-NULL");
    CHECK(strcmp(skill->id, "bash") == 0, "skill id correct");
    CHECK(strcmp(skill->name, "bash") == 0, "skill name correct");
    CHECK(strcmp(skill->type, "skill") == 0, "skill type correct");
    CHECK(skill->min_mana == 0, "min_mana correct");
    CHECK(skill->beats == 2, "beats correct");
    CHECK(skill->verbal == false, "verbal correct");
    CHECK(skill->somatic == true, "somatic correct");
    CHECK(skill->practiceable == true, "practiceable correct");

    skill_def_free(skill);
    toml_free_result(&result);
}

/* Test registry wrappers */
static void test_registry_wrappers(void)
{
    race_registry_t *rreg = race_registry_create();
    class_registry_t *creg = class_registry_create();
    skill_registry_t *sreg = skill_registry_create();

    CHECK(rreg != NULL, "race_registry_create");
    CHECK(creg != NULL, "class_registry_create");
    CHECK(sreg != NULL, "skill_registry_create");

    race_def_t *race = calloc(1, sizeof(race_def_t));
    printf("DEBUG: race = %p\\n", (void*)race);
    str_copy(race->id, "testrace", MAX_ID_LEN);
    str_copy(race->name, "Test Race", MAX_NAME_LEN);
    race->name[MAX_NAME_LEN - 1] = '\0';  // Ensure null termination
    printf("DEBUG: race->id = '%s', race->name = '%s'\\n", race->id, race->name);

    CHECK_ST(race_registry_add(rreg, "testrace", race), REG_OK, "race_registry_add");
    CHECK_ST(registry_finalize((REGISTRY *)rreg), REG_OK, "race_registry_finalize");
    race_def_t *found = race_registry_find(rreg, "testrace");
    printf("DEBUG: found = %p, race = %p\\n", (void*)found, (void*)race);
    CHECK(found != NULL, "race_registry_find returns definition");
    CHECK(found->name != NULL, "found race name is not NULL");
    printf("DEBUG: found->name = '%s' (len=%zu)\\n", found->name, strlen(found->name));
    CHECK(strcmp(found->name, "Test Race") == 0, "found race has correct name");

    race_registry_destroy(rreg);
    class_registry_destroy(creg);
    skill_registry_destroy(sreg);
}

/* Test content loading */
static void test_content_load(void)
{
    content_load_result_t result = content_load_stage1("../data");
    CHECK(result.success, "content_load_stage1 success");
    CHECK(result.races != NULL, "races registry created");
    CHECK(result.classes != NULL, "classes registry created");
    CHECK(result.skills != NULL, "skills registry created");
    CHECK(result.grants != NULL, "grant cache created");

    /* Check Human race loaded */
    race_def_t *human = race_registry_find(result.races, "human");
    CHECK(human != NULL, "human race found");
    CHECK(strcmp(human->name, "Human") == 0, "human race name correct");

    /* Check Warrior class loaded */
    class_def_t *warrior = class_registry_find(result.classes, "warrior");
    CHECK(warrior != NULL, "warrior class found");
    CHECK(strcmp(warrior->name, "Warrior") == 0, "warrior class name correct");

    /* Check skills loaded */
    skill_def_t *bash = skill_registry_find(result.skills, "bash");
    CHECK(bash != NULL, "bash skill found");
    CHECK(strcmp(bash->name, "bash") == 0, "bash skill name correct");

    skill_def_t *parry = skill_registry_find(result.skills, "parry");
    CHECK(parry != NULL, "parry skill found");

    /* Check grant cache */
    const grant_info_t *bash_info = grant_cache_lookup(result.grants, result.skills, "bash");
    CHECK(bash_info != NULL, "bash grant info exists");
    CHECK(bash_info->available_level == 1, "bash available_level = 1");
    CHECK(bash_info->max_proficiency == 95, "bash max_proficiency = 95");
    CHECK(strcmp(bash_info->source_class, "warrior") == 0, "bash source_class = warrior");
    CHECK(strcmp(bash_info->source_race, "") == 0, "bash source_race = empty (no race grant)");

    const grant_info_t *parry_info = grant_cache_lookup(result.grants, result.skills, "parry");
    CHECK(parry_info != NULL, "parry grant info exists");
    CHECK(parry_info->available_level == 3, "parry available_level = 3");
    CHECK(parry_info->max_proficiency == 85, "parry max_proficiency = 85");

    const grant_info_t *second_info = grant_cache_lookup(result.grants, result.skills, "second_attack");
    CHECK(second_info != NULL, "second_attack grant info exists");
    CHECK(second_info->available_level == 10, "second_attack available_level = 10");
    CHECK(second_info->max_proficiency == 95, "second_attack max_proficiency = 95");

    const grant_info_t *common_info = grant_cache_lookup(result.grants, result.skills, "common");
    CHECK(common_info != NULL, "common grant info exists");
    CHECK(common_info->available_level == 1, "common available_level = 1");
    CHECK(common_info->max_proficiency == 100, "common max_proficiency = 100");
    CHECK(strcmp(common_info->source_race, "human") == 0, "common source_race = human");

    /* Missing skill should return NULL */
    CHECK(grant_cache_lookup(result.grants, result.skills, "nonexistent") == NULL, "nonexistent skill returns NULL");

    content_load_result_free(&result);
}


static void test_content_load_cleanup(void)
{
    printf("Running test_content_load_cleanup...\n");

    /* Releasing an empty result must be safe. */
    content_load_result_t empty = {0};

    content_load_result_free(&empty);
    content_load_result_free(&empty);

    CHECK(!empty.success,
          "empty result remains unsuccessful");
    CHECK(empty.races == NULL,
          "empty result has no race registry");
    CHECK(empty.classes == NULL,
          "empty result has no class registry");
    CHECK(empty.skills == NULL,
          "empty result has no skill registry");
    CHECK(empty.grants == NULL,
          "empty result has no grant cache");
    CHECK(empty.error_msg == NULL,
          "empty result has no error message");

    /* NULL cleanup must also be safe. */
    content_load_result_free(NULL);

    CHECK(1, "NULL result cleanup is safe");

    /*
     * An empty temporary directory has none
     * of the required content subdirectories.
     */
    char temp_dir[] = "/tmp/6dragons-stage1-XXXXXX";

    if (mkdtemp(temp_dir) == NULL)
    {
        CHECK(0, "create temporary test directory");
        return;
    }

    content_load_result_t failed =
        content_load_stage1(temp_dir);

    CHECK(!failed.success,
          "missing content directories cause failure");
    CHECK(failed.races == NULL,
          "failed load releases race registry");
    CHECK(failed.classes == NULL,
          "failed load releases class registry");
    CHECK(failed.skills == NULL,
          "failed load releases skill registry");
    CHECK(failed.grants == NULL,
          "failed load releases grant cache");
    CHECK(failed.error_msg != NULL,
          "failed load provides error message");

    content_load_result_free(&failed);
    content_load_result_free(&failed);

    CHECK(!failed.success,
          "repeated cleanup preserves failure state");
    CHECK(failed.error_msg == NULL,
          "repeated cleanup clears error message");
    CHECK(failed.races == NULL &&
          failed.classes == NULL &&
          failed.skills == NULL &&
          failed.grants == NULL,
          "repeated cleanup leaves no data pointers");

    CHECK(rmdir(temp_dir) == 0,
          "temporary test directory removed");
}

int main(void)
{
    test_registry_basics();
    test_registry_ids();
    test_registry_add_dup();
    test_registry_lookup_index();
    test_registry_determinism();
    test_registry_namespaces();
    test_registry_growth();
    test_toml_parse();
    test_toml_error();
    test_race_def();
    test_class_def();
    test_skill_def();
    test_registry_wrappers();
    test_content_load();
    test_content_load_cleanup();

    printf("\n%s (passed=%d, failures=%d)\n", g_fail ? "TESTS FAILED" : "ALL TESTS PASSED", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
