/****************************************************************************
 * content_loader.h -- Stage 1 content loading.
 *
 * Loads minimal TOML definitions for Human race, Warrior class, and skills.
 ****************************************************************************/
#if !defined(CONTENT_LOADER_H)
#define CONTENT_LOADER_H

#include "h/defs_stage1.h"
#include "h/toml_simple.h"
#include <stdbool.h>

/* Load result */
typedef struct
{
    race_registry_t *races;
    class_registry_t *classes;
    skill_registry_t *skills;
    grant_cache_t *grants;
    bool success;
    char *error_msg;
} content_load_result_t;

/* Load all Stage 1 content from data/ directory */
content_load_result_t content_load_stage1(const char *data_dir);

/* Free load result */
void content_load_result_free(content_load_result_t *result);

#endif /* CONTENT_LOADER_H */