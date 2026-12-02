
/****************************************************************************
 * toml_simple.h -- Small TOML subset parser for Stage 1 definitions.
 *
 * Supported:
 * - Basic quoted strings
 * - Decimal integers
 * - Booleans
 * - Arrays
 * - Inline tables
 * - Regular tables and dotted table paths
 * - Arrays of tables
 * - Comments
 *
 * Not a complete TOML 1.0 implementation.
 ****************************************************************************/
#if !defined(TOML_SIMPLE_H)
#define TOML_SIMPLE_H

#include <stddef.h>
#include <stdbool.h>

/* TOML value types */
typedef enum
{
    TOML_NONE = 0,
    TOML_STRING,
    TOML_INTEGER,
    TOML_BOOLEAN,
    TOML_ARRAY,
    TOML_INLINE_TABLE
} toml_type_e;

/* Forward declaration */
struct toml_value_t;
struct toml_table_t;

/* Array of values */
typedef struct toml_array_t
{
    struct toml_value_t *values;
    size_t count;
    size_t capacity;
} toml_array_t;

/* Inline table (key-value pairs without nesting) */
typedef struct toml_inline_table_t
{
    char **keys;
    struct toml_value_t *values;
    size_t count;
    size_t capacity;
} toml_inline_table_t;

/* TOML value - discriminated union */
typedef struct toml_value_t
{
    toml_type_e type;
    union
    {
        char *string_val;
        long integer_val;
        bool boolean_val;
        toml_array_t array_val;
        toml_inline_table_t inline_table_val;
    } data;
} toml_value_t;

/* TOML table (root or [[array of tables]] entry) */
typedef struct toml_table_t
{
    char **keys;
    toml_value_t *values;
    size_t count;
    size_t capacity;
} toml_table_t;

/* Parse result */
typedef struct
{
    toml_table_t root;
    bool success;
    char *error_msg;
    size_t error_line;
} toml_parse_result_t;

/* Parse TOML from file */
toml_parse_result_t toml_parse_file(const char *filename);

/* Parse TOML from string */
toml_parse_result_t toml_parse_string(const char *input);

/* Free parse result */
void toml_free_result(toml_parse_result_t *result);

/* Lookup helpers */
const toml_value_t *toml_get(const toml_table_t *table, const char *key);
const char *toml_get_string(const toml_table_t *table, const char *key);
long toml_get_integer(const toml_table_t *table, const char *key);
long toml_get_integer_def(const toml_table_t *table, const char *key, long def);
bool toml_get_boolean(const toml_table_t *table, const char *key);
bool toml_get_boolean_def(const toml_table_t *table, const char *key, bool def);
const toml_array_t *toml_get_array(const toml_table_t *table, const char *key);
const toml_inline_table_t *toml_get_inline_table(const toml_table_t *table, const char *key);

/* Array helpers */
const toml_value_t *toml_array_get(const toml_array_t *arr, size_t index);
const char *toml_array_get_string(const toml_array_t *arr, size_t index);
long toml_array_get_integer(const toml_array_t *arr, size_t index);

/* Inline table helpers */
const toml_value_t *toml_inline_table_get(const toml_inline_table_t *t, const char *key);
const char *toml_inline_table_get_string(const toml_inline_table_t *t, const char *key);
long toml_inline_table_get_integer(const toml_inline_table_t *t, const char *key);
bool toml_inline_table_get_boolean(const toml_inline_table_t *t, const char *key);

/* Find all tables with a given name in array-of-tables syntax */
size_t toml_find_array_of_tables(const toml_table_t *root, const char *name, const toml_inline_table_t **out_tables, size_t max_out);

#endif /* TOML_SIMPLE_H */
