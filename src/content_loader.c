/****************************************************************************
 * content_loader.c -- Stage 1 content loading implementation.
 ****************************************************************************/
#include "h/content_loader.h"
#include "h/defs_stage1.h"
#include "h/toml_simple.h"
#include "h/registry.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>

/* Load a single TOML file into a registry */
static bool load_toml_file(const char *dir, const char *filename, void *reg,
                           void *(*from_toml)(const toml_table_t *),
                           reg_status (*reg_add)(void *, const char *, void *),
                           const char *type_name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, filename);

    toml_parse_result_t result = toml_parse_file(path);
    if (!result.success)
    {
        fprintf(stderr, "Failed to parse %s: %s (line %zu)\n", filename, result.error_msg, result.error_line);
        toml_free_result(&result);
        return false;
    }

    void *def = from_toml(&result.root);
    toml_free_result(&result);

    if (!def)
    {
        fprintf(stderr, "Failed to create %s from %s\n", type_name, filename);
        return false;
    }

    /* Extract ID from definition */
    const char *id = NULL;
    if (strcmp(type_name, "race") == 0)
        id = ((race_def_t *)def)->id;
    else if (strcmp(type_name, "class") == 0)
        id = ((class_def_t *)def)->id;
    else if (strcmp(type_name, "skill") == 0)
        id = ((skill_def_t *)def)->id;

    if (!id || id[0] == '\0')
    {
        fprintf(stderr, "%s definition missing ID in %s\n", type_name, filename);
        if (strcmp(type_name, "race") == 0) race_def_free((race_def_t *)def);
        else if (strcmp(type_name, "class") == 0) class_def_free((class_def_t *)def);
        else if (strcmp(type_name, "skill") == 0) skill_def_free((skill_def_t *)def);
        return false;
    }

    reg_status st = reg_add(reg, id, def);
    if (st != REG_OK)
    {
        fprintf(stderr, "Failed to add %s '%s' to registry: %d\n", type_name, id, st);
        if (strcmp(type_name, "race") == 0) race_def_free((race_def_t *)def);
        else if (strcmp(type_name, "class") == 0) class_def_free((class_def_t *)def);
        else if (strcmp(type_name, "skill") == 0) skill_def_free((skill_def_t *)def);
        return false;
    }

    return true;
}

/* Load all races from directory */
static bool load_races(const char *dir, race_registry_t *reg)
{
    DIR *d = opendir(dir);
    if (!d) return false;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL)
    {
        size_t len = strlen(ent->d_name);
        if (len >= 5 && strcmp(ent->d_name + len - 5, ".toml") == 0)
        {
            if (!load_toml_file(dir, ent->d_name, reg,
                                (void *(*)(const toml_table_t *))race_def_from_toml,
                                (reg_status (*)(void *, const char *, void *))race_registry_add,
                                "race"))
            {
                closedir(d);
                return false;
            }
        }
    }
    closedir(d);
    return true;
}

/* Load all classes from directory */
static bool load_classes(const char *dir, class_registry_t *reg)
{
    DIR *d = opendir(dir);
    if (!d) return false;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL)
    {
        size_t len = strlen(ent->d_name);
        if (len >= 5 && strcmp(ent->d_name + len - 5, ".toml") == 0)
        {
            if (!load_toml_file(dir, ent->d_name, reg,
                                (void *(*)(const toml_table_t *))class_def_from_toml,
                                (reg_status (*)(void *, const char *, void *))class_registry_add,
                                "class"))
            {
                closedir(d);
                return false;
            }
        }
    }
    closedir(d);
    return true;
}

/* Load all skills from directory */
static bool load_skills(const char *dir, skill_registry_t *reg)
{
    DIR *d = opendir(dir);
    if (!d) return false;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL)
    {
        size_t len = strlen(ent->d_name);
        if (len >= 5 && strcmp(ent->d_name + len - 5, ".toml") == 0)
        {
            if (!load_toml_file(dir, ent->d_name, reg,
                                (void *(*)(const toml_table_t *))skill_def_from_toml,
                                (reg_status (*)(void *, const char *, void *))skill_registry_add,
                                "skill"))
            {
                closedir(d);
                return false;
            }
        }
    }
    closedir(d);
    return true;
}

static void content_load_result_release_data(content_load_result_t *result)
{
    if (!result)
        return;

    if (result->grants)
    {
        grant_cache_free(result->grants);
        result->grants = NULL;
    }

    if (result->races)
    {
        race_registry_destroy(result->races);
        result->races = NULL;
    }

    if (result->classes)
    {
        class_registry_destroy(result->classes);
        result->classes = NULL;
    }

    if (result->skills)
    {
        skill_registry_destroy(result->skills);
        result->skills = NULL;
    }
}

content_load_result_t content_load_stage1(const char *data_dir)
{
    content_load_result_t result = {0};

    /* Create registries */
    result.races = race_registry_create();
    result.classes = class_registry_create();
    result.skills = skill_registry_create();

    if (!result.races || !result.classes || !result.skills)
    {
        result.success = false;
        if (asprintf(&result.error_msg, "Failed to create registries") < 0)
            result.error_msg = NULL;
        /* Clean up any registries that were created */
        content_load_result_release_data(&result);
        return result;
    }

    /* Build subdirectory paths */
    char race_dir[512], class_dir[512], skill_dir[512];
    snprintf(race_dir, sizeof(race_dir), "%s/races", data_dir);
    snprintf(class_dir, sizeof(class_dir), "%s/classes", data_dir);
    snprintf(skill_dir, sizeof(skill_dir), "%s/skills", data_dir);

    /* Load content */
    if (!load_races(race_dir, result.races))
    {
        result.success = false;
        if (asprintf(&result.error_msg, "Failed to load races from %s", race_dir) < 0)
            result.error_msg = NULL;
        /* Clean up all registries */
        content_load_result_release_data(&result);
        return result;
    }

    if (!load_classes(class_dir, result.classes))
    {
        result.success = false;
        if (asprintf(&result.error_msg, "Failed to load classes from %s", class_dir) < 0)
            result.error_msg = NULL;
        /* Clean up all registries */
        content_load_result_release_data(&result);
        return result;
    }

    if (!load_skills(skill_dir, result.skills))
    {
        result.success = false;
        if (asprintf(&result.error_msg, "Failed to load skills from %s", skill_dir) < 0)
            result.error_msg = NULL;
        /* Clean up all registries */
        content_load_result_release_data(&result);
        return result;
    }

    /* Finalize registries */
    if (registry_finalize((REGISTRY *)result.races) != REG_OK ||
        registry_finalize((REGISTRY *)result.classes) != REG_OK ||
        registry_finalize((REGISTRY *)result.skills) != REG_OK)
    {
        result.success = false;
        if (asprintf(&result.error_msg, "Failed to finalize registries") < 0)
            result.error_msg = NULL;
        /* Clean up all registries */
        content_load_result_release_data(&result);
        return result;
    }

    /* Build grant cache for Human + Warrior */
    result.grants = grant_cache_build(result.races, result.classes, result.skills,
                                       "human", "warrior");

    if (!result.grants)
    {
        result.success = false;
        if (asprintf(&result.error_msg, "Failed to build grant cache for human/warrior") < 0)
            result.error_msg = NULL;
        /* Clean up all registries */
        content_load_result_release_data(&result);
        return result;
    }

    result.success = true;
    return result;
}

void content_load_result_free(content_load_result_t *result)
{
    if (!result)
        return;

    content_load_result_release_data(result);

    free(result->error_msg);
    result->error_msg = NULL;

    result->success = false;
}
