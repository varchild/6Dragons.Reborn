/****************************************************************************
 * toml_simple.c -- Minimal TOML parser implementation.
 ****************************************************************************/
#include "h/toml_simple.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdarg.h>

/* Internal parser state */
typedef struct
{
    const char *input;
    size_t pos;
    size_t len;
    size_t line;
    char *error_msg;
} toml_parser_t;

/* Forward declarations */
static void parser_init(toml_parser_t *p, const char *input);
static void parser_error(toml_parser_t *p, const char *fmt, ...);
static bool parser_eof(const toml_parser_t *p);
static char parser_peek(const toml_parser_t *p);
static char parser_advance(toml_parser_t *p);
static void parser_skip_whitespace(toml_parser_t *p);
static void parser_skip_line(toml_parser_t *p);
static bool parser_match(toml_parser_t *p, const char *str);
static char *parser_parse_string(toml_parser_t *p);
static long parser_parse_integer(toml_parser_t *p);
static bool parser_parse_boolean(toml_parser_t *p);
static toml_value_t parser_parse_value(toml_parser_t *p);
static toml_array_t parser_parse_array(toml_parser_t *p);
static toml_inline_table_t parser_parse_inline_table(toml_parser_t *p);
static toml_table_t parser_parse_table(toml_parser_t *p)
{
    toml_table_t table = {0};
    int iterations = 0;

    while (!parser_eof(p))
    {
        iterations++;
        if (iterations > 10000) {
            fprintf(stderr, "parser_parse_table: too many iterations at pos %zu, char '%%c', breaking
", p->pos, parser_peek(p));
            break;
        }
        
        parser_skip_whitespace(p);
        if (parser_eof(p)) break;

        char c = parser_peek(p);
        if (c == '#')
        {
            parser_skip_line(p);
            continue;
        }
        if (c == '
' || c == '')
        {
            parser_advance(p);
            continue;
        }
        if (c == '[')
        {
            /* Check for [[array of tables]] */
            size_t saved_pos = p->pos;
            parser_advance(p);
            if (parser_peek(p) == '[')
            {
                fprintf(stderr, "Found [[ at pos %%zu, skipping line
", p->pos);
                /* Skip this line */
                parser_skip_line(p);
                continue;
            }
            /* This is a new regular table - stop parsing this one */
            p->pos = saved_pos;
            break;
        }

        parser_parse_key_value(p, &table);
    }

    return table;
}

/* Set parser error */
static void parser_error(toml_parser_t *p, const char *fmt, ...)
{
    if (p->error_msg) return; /* Keep first error */
    va_list args;
    va_start(args, fmt);
    vasprintf(&p->error_msg, fmt, args);
    va_end(args);
}

/* Check if at end of input */
static bool parser_eof(const toml_parser_t *p)
{
    return p->pos >= p->len;
}

/* Peek at current character */
static char parser_peek(const toml_parser_t *p)
{
    if (parser_eof(p)) return '\0';
    return p->input[p->pos];
}

/* Advance and return current character */
static char parser_advance(toml_parser_t *p)
{
    if (parser_eof(p)) return '\0';
    char c = p->input[p->pos++];
    if (c == '\n') p->line++;
    return c;
}

/* Skip whitespace (including newlines) */
static void parser_skip_whitespace(toml_parser_t *p)
{
    while (!parser_eof(p))
    {
        char c = parser_peek(p);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            parser_advance(p);
        else
            break;
    }
}

/* Skip to end of line */
static void parser_skip_line(toml_parser_t *p)
{
    while (!parser_eof(p) && parser_advance(p) != '\n') {}
}

/* Try to match a string */
static bool parser_match(toml_parser_t *p, const char *str)
{
    size_t len = strlen(str);
    if (p->pos + len > p->len) return false;
    if (strncmp(p->input + p->pos, str, len) == 0)
    {
        p->pos += len;
        return true;
    }
    return false;
}

/* Parse a key (quoted or bare) */
static char *parser_parse_key(toml_parser_t *p)
{
    parser_skip_whitespace(p);
    char c = parser_peek(p);
    
    if (c == '"')
    {
        return parser_parse_string(p);
    }
    else
    {
        /* Bare key - parse alphanumeric, underscore, dash */
        size_t start = p->pos;
        while (!parser_eof(p))
        {
            c = parser_peek(p);
            if (isalnum(c) || c == '_' || c == '-' || c == '.')
                parser_advance(p);
            else
                break;
        }
        
        if (p->pos == start)
        {
            parser_error(p, "Expected key at line %zu", p->line);
            return NULL;
        }
        
        size_t len = p->pos - start;
        char *result = malloc(len + 1);
        memcpy(result, p->input + start, len);
        result[len] = '\0';
        return result;
    }
}

/* Parse a basic string */
static char *parser_parse_string(toml_parser_t *p)
{
    if (parser_peek(p) != '"')
    {
        parser_error(p, "Expected string at line %zu", p->line);
        return NULL;
    }
    parser_advance(p); /* Skip opening quote */

    size_t start = p->pos;
    while (!parser_eof(p) && parser_peek(p) != '"')
    {
        if (parser_peek(p) == '\\')
        {
            parser_advance(p); /* Skip escape */
            if (!parser_eof(p)) parser_advance(p); /* Skip escaped char */
        }
        else
        {
            parser_advance(p);
        }
    }

    if (parser_eof(p))
    {
        parser_error(p, "Unterminated string at line %zu", p->line);
        return NULL;
    }

    size_t len = p->pos - start;
    char *result = malloc(len + 1);
    memcpy(result, p->input + start, len);
    result[len] = '\0';

    parser_advance(p); /* Skip closing quote */
    return result;
}

/* Parse integer */
static long parser_parse_integer(toml_parser_t *p)
{
    parser_skip_whitespace(p);
    bool neg = false;
    if (parser_peek(p) == '-')
    {
        neg = true;
        parser_advance(p);
    }
    else if (parser_peek(p) == '+')
    {
        parser_advance(p);
    }

    long val = 0;
    bool has_digits = false;
    while (!parser_eof(p) && isdigit(parser_peek(p)))
    {
        val = val * 10 + (parser_advance(p) - '0');
        has_digits = true;
    }

    if (!has_digits)
    {
        parser_error(p, "Expected integer at line %zu", p->line);
        return 0;
    }

    return neg ? -val : val;
}

/* Parse boolean */
static bool parser_parse_boolean(toml_parser_t *p)
{
    parser_skip_whitespace(p);
    if (parser_match(p, "true")) return true;
    if (parser_match(p, "false")) return false;
    parser_error(p, "Expected boolean at line %zu", p->line);
    return false;
}

/* Parse array */
static toml_array_t parser_parse_array(toml_parser_t *p)
{
    toml_array_t arr = {0};
    if (parser_peek(p) != '[')
    {
        parser_error(p, "Expected array at line %zu", p->line);
        return arr;
    }
    parser_advance(p); /* Skip '[' */

    while (!parser_eof(p))
    {
        parser_skip_whitespace(p);
        if (parser_peek(p) == ']')
        {
            parser_advance(p);
            break;
        }
        if (parser_peek(p) == ',')
        {
            parser_advance(p);
            parser_skip_whitespace(p);
            continue;
        }

        array_ensure_capacity(&arr, arr.count + 1);
        arr.values[arr.count++] = parser_parse_value(p);

        parser_skip_whitespace(p);
        if (parser_peek(p) == ',')
        {
            parser_advance(p);
        }
        else if (parser_peek(p) != ']')
        {
            parser_error(p, "Expected ',' or ']' in array at line %zu", p->line);
            break;
        }
    }

    return arr;
}

/* Parse inline table */
static toml_inline_table_t parser_parse_inline_table(toml_parser_t *p)
{
    toml_inline_table_t t = {0};
    if (parser_peek(p) != '{')
    {
        parser_error(p, "Expected inline table at line %zu", p->line);
        return t;
    }
    parser_advance(p); /* Skip '{' */

    while (!parser_eof(p))
    {
        parser_skip_whitespace(p);
        if (parser_peek(p) == '}')
        {
            parser_advance(p);
            break;
        }

        char *key = parser_parse_string(p);
        if (!key) break;

        parser_skip_whitespace(p);
        if (parser_peek(p) != '=')
        {
            parser_error(p, "Expected '=' in inline table at line %zu", p->line);
            free(key);
            break;
        }
        parser_advance(p); /* Skip '=' */

        inline_table_ensure_capacity(&t, t.count + 1);
        t.keys[t.count] = key;
        t.values[t.count++] = parser_parse_value(p);

        parser_skip_whitespace(p);
        if (parser_peek(p) == ',')
        {
            parser_advance(p);
        }
        else if (parser_peek(p) != '}')
        {
            parser_error(p, "Expected ',' or '}' in inline table at line %zu", p->line);
            break;
        }
    }

    return t;
}

/* Parse a value (string, integer, boolean, array, inline table) */
static toml_value_t parser_parse_value(toml_parser_t *p)
{
    toml_value_t v = {0};
    parser_skip_whitespace(p);

    char c = parser_peek(p);
    if (c == '"')
    {
        v.type = TOML_STRING;
        v.data.string_val = parser_parse_string(p);
    }
    else if (c == '[')
    {
        v.type = TOML_ARRAY;
        v.data.array_val = parser_parse_array(p);
    }
    else if (c == '{')
    {
        v.type = TOML_INLINE_TABLE;
        v.data.inline_table_val = parser_parse_inline_table(p);
    }
    else if (c == 't' || c == 'f')
    {
        v.type = TOML_BOOLEAN;
        v.data.boolean_val = parser_parse_boolean(p);
    }
    else if (isdigit(c) || c == '-' || c == '+')
    {
        v.type = TOML_INTEGER;
        v.data.integer_val = parser_parse_integer(p);
    }
    else
    {
        parser_error(p, "Unexpected character '%c' at line %zu", c, p->line);
    }

    return v;
}

/* Parse key = value pair */
static bool parser_parse_key_value(toml_parser_t *p, toml_table_t *table)
{
    parser_skip_whitespace(p);
    if (parser_eof(p) || parser_peek(p) == ']' || parser_peek(p) == '}') return false;

    char *key = parser_parse_key(p);
    if (!key) return false;

    parser_skip_whitespace(p);
    if (parser_peek(p) != '=')
    {
        parser_error(p, "Expected '=' after key at line %zu", p->line);
        free(key);
        return false;
    }
    parser_advance(p); /* Skip '=' */

    table_ensure_capacity(table, table->count + 1);
    table->keys[table->count] = key;
    table->values[table->count++] = parser_parse_value(p);

    return true;
}

/* Parse a table (root or [[array of tables]] entry) */
static toml_table_t parser_parse_table(toml_parser_t *p)
{
    toml_table_t table = {0};
    int iterations = 0;

    while (!parser_eof(p))
    {
        iterations++;
        if (iterations > 10000) {
            fprintf(stderr, "parser_parse_table: too many iterations at pos %zu, char '%%c', breaking
", p->pos, parser_peek(p));
            break;
        }
        
        parser_skip_whitespace(p);
        if (parser_eof(p)) break;

        char c = parser_peek(p);
        if (c == '#')
        {
            parser_skip_line(p);
            continue;
        }
        if (c == '\n' || c == '\r')
        {
            parser_advance(p);
            continue;
        }
        if (c == '[')
        {
            /* Check for [[array of tables]] */
            size_t saved_pos = p->pos;
            parser_advance(p);
            if (parser_peek(p) == '[')
            {
                fprintf(stderr, "Found [[ at pos %%zu, skipping line\n", p->pos);
                /* Skip this line */
                parser_skip_line(p);
                continue;
            }
            /* This is a new regular table - stop parsing this one */
            p->pos = saved_pos;
            break;
        }

        parser_parse_key_value(p, &table);
    }

    return table;
}

/* Ensure table capacity */
static void table_ensure_capacity(toml_table_t *t, size_t needed)
{
    if (t->capacity >= needed) return;
    size_t new_cap = t->capacity ? t->capacity * 2 : 8;
    while (new_cap < needed) new_cap *= 2;
    t->keys = realloc(t->keys, new_cap * sizeof(char *));
    t->values = realloc(t->values, new_cap * sizeof(toml_value_t));
    t->capacity = new_cap;
}

/* Ensure array capacity */
static void array_ensure_capacity(toml_array_t *a, size_t needed)
{
    if (a->capacity >= needed) return;
    size_t new_cap = a->capacity ? a->capacity * 2 : 8;
    while (new_cap < needed) new_cap *= 2;
    a->values = realloc(a->values, new_cap * sizeof(toml_value_t));
    a->capacity = new_cap;
}

/* Ensure inline table capacity */
static void inline_table_ensure_capacity(toml_inline_table_t *t, size_t needed)
{
    if (t->capacity >= needed) return;
    size_t new_cap = t->capacity ? t->capacity * 2 : 8;
    while (new_cap < needed) new_cap *= 2;
    t->keys = realloc(t->keys, new_cap * sizeof(char *));
    t->values = realloc(t->values, new_cap * sizeof(toml_value_t));
    t->capacity = new_cap;
}

/* Free a value */
static void value_free(toml_value_t *v)
{
    switch (v->type)
    {
        case TOML_STRING:
            free(v->data.string_val);
            break;
        case TOML_ARRAY:
            array_free(&v->data.array_val);
            break;
        case TOML_INLINE_TABLE:
            inline_table_free(&v->data.inline_table_val);
            break;
        default:
            break;
    }
    v->type = TOML_NONE;
}

/* Free table */
static void table_free(toml_table_t *t)
{
    for (size_t i = 0; i < t->count; i++)
    {
        free(t->keys[i]);
        value_free(&t->values[i]);
    }
    free(t->keys);
    free(t->values);
    t->keys = NULL;
    t->values = NULL;
    t->count = 0;
    t->capacity = 0;
}

/* Free array */
static void array_free(toml_array_t *a)
{
    for (size_t i = 0; i < a->count; i++)
        value_free(&a->values[i]);
    free(a->values);
    a->values = NULL;
    a->count = 0;
    a->capacity = 0;
}

/* Free inline table */
static void inline_table_free(toml_inline_table_t *t)
{
    for (size_t i = 0; i < t->count; i++)
    {
        free(t->keys[i]);
        value_free(&t->values[i]);
    }
    free(t->keys);
    free(t->values);
    t->keys = NULL;
    t->values = NULL;
    t->count = 0;
    t->capacity = 0;
}

/* Parse TOML from file */
toml_parse_result_t toml_parse_file(const char *filename)
{
    toml_parse_result_t result = {0};

    FILE *fp = fopen(filename, "r");
    if (!fp)
    {
        result.success = false;
        asprintf(&result.error_msg, "Cannot open file: %s", filename);
        return result;
    }

    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    char *content = malloc(len + 1);
    fread(content, 1, len, fp);
    content[len] = '\0';
    fclose(fp);

    result = toml_parse_string(content);
    free(content);
    return result;
}

/* Parse TOML from string */
toml_parse_result_t toml_parse_string(const char *input)
{
    toml_parse_result_t result = {0};
    toml_parser_t parser = {0};

    parser_init(&parser, input);
    result.root = parser_parse_table(&parser);

    if (parser.error_msg)
    {
        result.success = false;
        result.error_msg = parser.error_msg;
        result.error_line = parser.line;
        table_free(&result.root);
    }
    else
    {
        result.success = true;
    }

    return result;
}

/* Free parse result */
void toml_free_result(toml_parse_result_t *result)
{
    if (result)
    {
        table_free(&result->root);
        free(result->error_msg);
        result->error_msg = NULL;
        result->success = false;
    }
}

/* Lookup helpers */
const toml_value_t *toml_get(const toml_table_t *table, const char *key)
{
    for (size_t i = 0; i < table->count; i++)
    {
        if (strcmp(table->keys[i], key) == 0)
            return &table->values[i];
    }
    return NULL;
}

const char *toml_get_string(const toml_table_t *table, const char *key)
{
    const toml_value_t *v = toml_get(table, key);
    return (v && v->type == TOML_STRING) ? v->data.string_val : NULL;
}

long toml_get_integer(const toml_table_t *table, const char *key)
{
    const toml_value_t *v = toml_get(table, key);
    return (v && v->type == TOML_INTEGER) ? v->data.integer_val : 0;
}

long toml_get_integer_def(const toml_table_t *table, const char *key, long def)
{
    const toml_value_t *v = toml_get(table, key);
    return (v && v->type == TOML_INTEGER) ? v->data.integer_val : def;
}

bool toml_get_boolean_def(const toml_table_t *table, const char *key, bool def)
{
    const toml_value_t *v = toml_get(table, key);
    return (v && v->type == TOML_BOOLEAN) ? v->data.boolean_val : def;
}

const toml_array_t *toml_get_array(const toml_table_t *table, const char *key)
{
    const toml_value_t *v = toml_get(table, key);
    return (v && v->type == TOML_ARRAY) ? &v->data.array_val : NULL;
}

const toml_inline_table_t *toml_get_inline_table(const toml_table_t *table, const char *key)
{
    const toml_value_t *v = toml_get(table, key);
    return (v && v->type == TOML_INLINE_TABLE) ? &v->data.inline_table_val : NULL;
}

/* Array helpers */
const toml_value_t *toml_array_get(const toml_array_t *arr, size_t index)
{
    return (arr && index < arr->count) ? &arr->values[index] : NULL;
}

const char *toml_array_get_string(const toml_array_t *arr, size_t index)
{
    const toml_value_t *v = toml_array_get(arr, index);
    return (v && v->type == TOML_STRING) ? v->data.string_val : NULL;
}

long toml_array_get_integer(const toml_array_t *arr, size_t index)
{
    const toml_value_t *v = toml_array_get(arr, index);
    return (v && v->type == TOML_INTEGER) ? v->data.integer_val : 0;
}

/* Inline table helpers */
const toml_value_t *toml_inline_table_get(const toml_inline_table_t *t, const char *key)
{
    for (size_t i = 0; i < t->count; i++)
    {
        if (strcmp(t->keys[i], key) == 0)
            return &t->values[i];
    }
    return NULL;
}

const char *toml_inline_table_get_string(const toml_inline_table_t *t, const char *key)
{
    const toml_value_t *v = toml_inline_table_get(t, key);
    return (v && v->type == TOML_STRING) ? v->data.string_val : NULL;
}

long toml_inline_table_get_integer(const toml_inline_table_t *t, const char *key)
{
    const toml_value_t *v = toml_inline_table_get(t, key);
    return (v && v->type == TOML_INTEGER) ? v->data.integer_val : 0;
}

bool toml_inline_table_get_boolean(const toml_inline_table_t *t, const char *key)
{
    const toml_value_t *v = toml_inline_table_get(t, key);
    return (v && v->type == TOML_BOOLEAN) ? v->data.boolean_val : false;
}

/* Find all tables with a given name in array-of-tables syntax */
size_t toml_find_array_of_tables(const toml_table_t *root, const char *name, const toml_inline_table_t **out_tables, size_t max_out)
{
    size_t found = 0;
    for (size_t i = 0; i < root->count && found < max_out; i++)
    {
        if (strcmp(root->keys[i], name) == 0 && root->values[i].type == TOML_ARRAY)
        {
            const toml_array_t *arr = &root->values[i].data.array_val;
            for (size_t j = 0; j < arr->count && found < max_out; j++)
            {
                if (arr->values[j].type == TOML_INLINE_TABLE)
                {
                    out_tables[found++] = &arr->values[j].data.inline_table_val;
                }
            }
        }
    }
    return found;
}
