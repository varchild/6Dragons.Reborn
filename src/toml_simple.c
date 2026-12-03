
/****************************************************************************
 * toml_simple.c -- Small, schema-independent TOML subset parser.
 *
 * Supported:
 *   - Strings (basic quoted strings and common escapes)
 *   - Decimal integers, including digit separators
 *   - Booleans
 *   - Arrays, including multiline arrays and trailing commas
 *   - Inline tables
 *   - Regular tables: [section] and dotted table paths
 *   - Arrays of tables: [[section]]
 *   - Bare and quoted keys
 *   - Comments
 *
 * Regular tables and array-of-tables are represented using the existing
 * TOML_INLINE_TABLE and TOML_ARRAY value types.
 *
 * This is NOT a complete TOML 1.0 implementation.
 ****************************************************************************/

#include "h/toml_simple.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>

/* ------------------------------------------------------------------------- */
/* Parser state                                                              */
/* ------------------------------------------------------------------------- */

typedef struct
{
    const char *input;
    size_t pos;
    size_t len;
    size_t line;
    char *error_msg;
    toml_table_t root;
    toml_table_t *current_table;
} toml_parser_t;

static void parser_error(toml_parser_t *p, const char *fmt, ...);
static void parser_skip_horizontal_space(toml_parser_t *p);
static void parser_skip_value_space(toml_parser_t *p);
static void parser_skip_comment(toml_parser_t *p);
static char *parser_parse_key(toml_parser_t *p);
static toml_value_t parser_parse_value(toml_parser_t *p);
static bool parser_parse_document(toml_parser_t *p);

/* ------------------------------------------------------------------------- */
/* Memory helpers                                                            */
/* ------------------------------------------------------------------------- */

static char *string_duplicate(const char *s)
{
    size_t len;
    char *copy;

    if (!s)
        return NULL;

    len = strlen(s);
    copy = malloc(len + 1);

    if (!copy)
        return NULL;

    memcpy(copy, s, len + 1);
    return copy;
}

static char *string_duplicate_range(const char *start, size_t len)
{
    char *copy = malloc(len + 1);

    if (!copy)
        return NULL;

    memcpy(copy, start, len);
    copy[len] = '\0';
    return copy;
}

static bool grow_array(void **data, size_t *capacity,
                       size_t needed, size_t element_size)
{
    size_t new_capacity;
    void *new_data;

    if (*capacity >= needed)
        return true;

    new_capacity = *capacity ? *capacity : 8;

    while (new_capacity < needed)
    {
        if (new_capacity > SIZE_MAX / 2)
            return false;

        new_capacity *= 2;
    }

    if (element_size && new_capacity > SIZE_MAX / element_size)
        return false;

    new_data = realloc(*data, new_capacity * element_size);

    if (!new_data)
        return false;

    *data = new_data;
    *capacity = new_capacity;

    return true;
}

/* ------------------------------------------------------------------------- */
/* Value cleanup                                                             */
/* ------------------------------------------------------------------------- */

static void value_free(toml_value_t *value);

static void table_free(toml_table_t *table)
{
    size_t i;

    if (!table)
        return;

    for (i = 0; i < table->count; i++)
    {
        free(table->keys[i]);
        value_free(&table->values[i]);
    }

    free(table->keys);
    free(table->values);

    table->keys = NULL;
    table->values = NULL;
    table->count = 0;
    table->capacity = 0;
}

static void array_free(toml_array_t *array)
{
    size_t i;

    if (!array)
        return;

    for (i = 0; i < array->count; i++)
        value_free(&array->values[i]);

    free(array->values);

    array->values = NULL;
    array->count = 0;
    array->capacity = 0;
}

static void inline_table_free(toml_inline_table_t *table)
{
    size_t i;

    if (!table)
        return;

    for (i = 0; i < table->count; i++)
    {
        free(table->keys[i]);
        value_free(&table->values[i]);
    }

    free(table->keys);
    free(table->values);

    table->keys = NULL;
    table->values = NULL;
    table->count = 0;
    table->capacity = 0;
}

static void value_free(toml_value_t *value)
{
    if (!value)
        return;

    switch (value->type)
    {
        case TOML_STRING:
            free(value->data.string_val);
            break;

        case TOML_ARRAY:
            array_free(&value->data.array_val);
            break;

        case TOML_INLINE_TABLE:
            inline_table_free(&value->data.inline_table_val);
            break;

        default:
            break;
    }

    memset(value, 0, sizeof(*value));
}

/* ------------------------------------------------------------------------- */
/* Table insertion and lookup                                                */
/* ------------------------------------------------------------------------- */

static const toml_value_t *table_find_value(const toml_table_t *table,
                                            const char *key)
{
    size_t i;

    if (!table || !key)
        return NULL;

    for (i = 0; i < table->count; i++)
    {
        if (strcmp(table->keys[i], key) == 0)
            return &table->values[i];
    }

    return NULL;
}

static toml_value_t *table_find_value_mutable(toml_table_t *table,
                                              const char *key)
{
    size_t i;

    if (!table || !key)
        return NULL;

    for (i = 0; i < table->count; i++)
    {
        if (strcmp(table->keys[i], key) == 0)
            return &table->values[i];
    }

    return NULL;
}

static bool table_insert(toml_table_t *table, const char *key,
                         toml_value_t *value)
{
    char *key_copy;

    if (table_find_value(table, key))
        return false;

    if (!grow_array((void **)&table->keys, &table->capacity,
                    table->count + 1, sizeof(char *)))
        return false;

    /*
     * The keys and values arrays must have the same capacity.
     * Realloc the values array separately, using the capacity already
     * established by the keys allocation.
     */
    {
        toml_value_t *new_values =
            realloc(table->values,
                    table->capacity * sizeof(toml_value_t));

        if (!new_values)
            return false;

        table->values = new_values;
    }

    key_copy = string_duplicate(key);

    if (!key_copy)
        return false;

    table->keys[table->count] = key_copy;
    table->values[table->count] = *value;
    table->count++;

    memset(value, 0, sizeof(*value));

    return true;
}

static bool inline_table_insert(toml_inline_table_t *table,
                                const char *key, toml_value_t *value)
{
    char *key_copy;

    if (!table || !key || !value)
        return false;

    for (size_t i = 0; i < table->count; i++)
    {
        if (strcmp(table->keys[i], key) == 0)
            return false;
    }

    if (!grow_array((void **)&table->keys, &table->capacity,
                    table->count + 1, sizeof(char *)))
        return false;

    {
        toml_value_t *new_values =
            realloc(table->values,
                    table->capacity * sizeof(toml_value_t));

        if (!new_values)
            return false;

        table->values = new_values;
    }

    key_copy = string_duplicate(key);

    if (!key_copy)
        return false;

    table->keys[table->count] = key_copy;
    table->values[table->count] = *value;
    table->count++;

    memset(value, 0, sizeof(*value));

    return true;
}

static bool array_append(toml_array_t *array, toml_value_t *value)
{
    if (!grow_array((void **)&array->values, &array->capacity,
                    array->count + 1, sizeof(toml_value_t)))
        return false;

    array->values[array->count++] = *value;
    memset(value, 0, sizeof(*value));

    return true;
}

/* ------------------------------------------------------------------------- */
/* Character and whitespace handling                                         */
/* ------------------------------------------------------------------------- */

static bool parser_eof(const toml_parser_t *p)
{
    return p->pos >= p->len;
}

static char parser_peek(const toml_parser_t *p)
{
    return parser_eof(p) ? '\0' : p->input[p->pos];
}

static char parser_peek_next(const toml_parser_t *p)
{
    if (p->pos + 1 >= p->len)
        return '\0';

    return p->input[p->pos + 1];
}

static char parser_advance(toml_parser_t *p)
{
    char c;

    if (parser_eof(p))
        return '\0';

    c = p->input[p->pos++];

    if (c == '\n')
        p->line++;

    return c;
}

static void parser_skip_horizontal_space(toml_parser_t *p)
{
    while (!parser_eof(p))
    {
        char c = parser_peek(p);

        if (c == ' ' || c == '\t' || c == '\r')
            parser_advance(p);
        else
            break;
    }
}

static void parser_skip_value_space(toml_parser_t *p)
{
    while (!parser_eof(p))
    {
        char c = parser_peek(p);

        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            parser_advance(p);
        else if (c == '#')
        {
            while (!parser_eof(p) && parser_peek(p) != '\n')
                parser_advance(p);
        }
        else
            break;
    }
}

static void parser_skip_comment(toml_parser_t *p)
{
    if (parser_peek(p) != '#')
        return;

    while (!parser_eof(p) && parser_peek(p) != '\n')
        parser_advance(p);
}

static void parser_skip_to_next_line(toml_parser_t *p)
{
    while (!parser_eof(p) && parser_peek(p) != '\n')
        parser_advance(p);

    if (!parser_eof(p))
        parser_advance(p);
}

/* ------------------------------------------------------------------------- */
/* Errors                                                                    */
/* ------------------------------------------------------------------------- */

static void parser_error(toml_parser_t *p, const char *fmt, ...)
{
    va_list args;
    va_list copy;
    int needed;
    char *message;

    if (p->error_msg)
        return;

    va_start(args, fmt);
    va_copy(copy, args);

    needed = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);

    if (needed < 0)
    {
        va_end(args);
        return;
    }

    message = malloc((size_t)needed + 1);

    if (!message)
    {
        va_end(args);
        return;
    }

    vsnprintf(message, (size_t)needed + 1, fmt, args);
    va_end(args);

    p->error_msg = message;
}

/* ------------------------------------------------------------------------- */
/* Keys                                                                      */
/* ------------------------------------------------------------------------- */

static char *parser_parse_string(toml_parser_t *p);

static char *parser_parse_key(toml_parser_t *p)
{
    char c;
    size_t start;

    parser_skip_horizontal_space(p);

    c = parser_peek(p);

    if (c == '"')
        return parser_parse_string(p);

    if (c == '\'')
    {
        parser_error(p, "Literal quoted keys are not supported at line %zu",
                     p->line);
        return NULL;
    }

    start = p->pos;

    while (!parser_eof(p))
    {
        c = parser_peek(p);

        if (isalnum((unsigned char)c) || c == '_' || c == '-')
            parser_advance(p);
        else
            break;
    }

    if (p->pos == start)
    {
        parser_error(p, "Expected key at line %zu", p->line);
        return NULL;
    }

    return string_duplicate_range(p->input + start, p->pos - start);
}

/* ------------------------------------------------------------------------- */
/* Strings                                                                   */
/* ------------------------------------------------------------------------- */

static char *parser_parse_string(toml_parser_t *p)
{
    char quote = parser_peek(p);
    char *result;
    size_t capacity = 32;
    size_t length = 0;

    if (quote != '"')
    {
        parser_error(p, "Expected basic string at line %zu", p->line);
        return NULL;
    }

    parser_advance(p);

    result = malloc(capacity);

    if (!result)
    {
        parser_error(p, "Out of memory at line %zu", p->line);
        return NULL;
    }

    while (!parser_eof(p))
    {
        char c = parser_advance(p);

        if (c == quote)
        {
            result[length] = '\0';
            return result;
        }

        if (c == '\n' || c == '\r')
        {
            free(result);
            parser_error(p, "Newline in basic string at line %zu", p->line);
            return NULL;
        }

        if (c == '\\')
        {
            char escaped = parser_advance(p);

            switch (escaped)
            {
                case '"':  c = '"';  break;
                case '\\': c = '\\'; break;
                case 'n':  c = '\n'; break;
                case 'r':  c = '\r'; break;
                case 't':  c = '\t'; break;
                case 'b':  c = '\b'; break;
                case 'f':  c = '\f'; break;

                default:
                    free(result);
                    parser_error(p, "Unsupported string escape at line %zu",
                                 p->line);
                    return NULL;
            }
        }

        if (length + 2 > capacity)
        {
            size_t new_capacity = capacity * 2;
            char *new_result = realloc(result, new_capacity);

            if (!new_result)
            {
                free(result);
                parser_error(p, "Out of memory at line %zu", p->line);
                return NULL;
            }

            result = new_result;
            capacity = new_capacity;
        }

        result[length++] = c;
    }

    free(result);
    parser_error(p, "Unterminated string at line %zu", p->line);
    return NULL;
}

/* ------------------------------------------------------------------------- */
/* Integers                                                                  */
/* ------------------------------------------------------------------------- */

static bool parser_parse_integer(toml_parser_t *p, long *result)
{
    size_t start = p->pos;
    size_t length;
    char *text;
    char *end;
    long value;

    if (parser_peek(p) == '+' || parser_peek(p) == '-')
        parser_advance(p);

    while (!parser_eof(p))
    {
        char c = parser_peek(p);

        if (isdigit((unsigned char)c) || c == '_')
            parser_advance(p);
        else
            break;
    }

    length = p->pos - start;

    if (length == 0)
    {
        parser_error(p, "Expected integer at line %zu", p->line);
        return false;
    }

    text = malloc(length + 1);

    if (!text)
    {
        parser_error(p, "Out of memory at line %zu", p->line);
        return false;
    }

    {
        size_t i;
        size_t j = 0;

        for (i = 0; i < length; i++)
        {
            if (p->input[start + i] != '_')
                text[j++] = p->input[start + i];
        }

        text[j] = '\0';
    }

    errno = 0;
    value = strtol(text, &end, 10);

    if (errno == ERANGE || *end != '\0' || end == text)
    {
        free(text);
        parser_error(p, "Invalid or out-of-range integer at line %zu",
                     p->line);
        return false;
    }

    free(text);
    *result = value;

    return true;
}

/* ------------------------------------------------------------------------- */
/* Forward declarations for recursive values                                 */
/* ------------------------------------------------------------------------- */

static toml_array_t parser_parse_array(toml_parser_t *p);
static toml_inline_table_t parser_parse_inline_table(toml_parser_t *p);

/* ------------------------------------------------------------------------- */
/* Values                                                                    */
/* ------------------------------------------------------------------------- */

static toml_value_t parser_parse_value(toml_parser_t *p)
{
    toml_value_t value = {0};
    char c;

    parser_skip_value_space(p);
    c = parser_peek(p);

    if (c == '"')
    {
        value.type = TOML_STRING;
        value.data.string_val = parser_parse_string(p);

        if (!value.data.string_val)
            value.type = TOML_NONE;
    }
    else if (c == '[')
    {
        value.type = TOML_ARRAY;
        value.data.array_val = parser_parse_array(p);
    }
    else if (c == '{')
    {
        value.type = TOML_INLINE_TABLE;
        value.data.inline_table_val = parser_parse_inline_table(p);
    }
    else if (c == 't' && p->pos + 4 <= p->len &&
             strncmp(p->input + p->pos, "true", 4) == 0)
    {
        p->pos += 4;
        value.type = TOML_BOOLEAN;
        value.data.boolean_val = true;
    }
    else if (c == 'f' && p->pos + 5 <= p->len &&
             strncmp(p->input + p->pos, "false", 5) == 0)
    {
        p->pos += 5;
        value.type = TOML_BOOLEAN;
        value.data.boolean_val = false;
    }
    else if (isdigit((unsigned char)c) || c == '+' || c == '-')
    {
        value.type = TOML_INTEGER;

        if (!parser_parse_integer(p, &value.data.integer_val))
            value.type = TOML_NONE;
    }
    else
    {
        parser_error(p, "Unsupported value beginning with '%c' at line %zu",
                     c ? c : '?', p->line);
    }

    return value;
}

/* ------------------------------------------------------------------------- */
/* Arrays                                                                    */
/* ------------------------------------------------------------------------- */

static toml_array_t parser_parse_array(toml_parser_t *p)
{
    toml_array_t array = {0};

    if (parser_peek(p) != '[')
    {
        parser_error(p, "Expected '[' at line %zu", p->line);
        return array;
    }

    parser_advance(p);
    parser_skip_value_space(p);

    while (!parser_eof(p) && !p->error_msg)
    {
        toml_value_t value = {0};
        char c = parser_peek(p);

        if (c == ']')
        {
            parser_advance(p);
            return array;
        }

        value = parser_parse_value(p);

        if (p->error_msg || value.type == TOML_NONE)
        {
            value_free(&value);
            break;
        }

        if (!array_append(&array, &value))
        {
            value_free(&value);
            parser_error(p, "Out of memory while parsing array at line %zu",
                         p->line);
            break;
        }

        parser_skip_value_space(p);

        c = parser_peek(p);

        if (c == ',')
        {
            parser_advance(p);
            parser_skip_value_space(p);
        }
        else if (c != ']')
        {
            parser_error(p, "Expected ',' or ']' in array at line %zu",
                         p->line);
            break;
        }
    }

    if (!p->error_msg)
        parser_error(p, "Unterminated array at line %zu", p->line);

    array_free(&array);
    return array;
}

/* ------------------------------------------------------------------------- */
/* Inline tables                                                             */
/* ------------------------------------------------------------------------- */

static toml_inline_table_t parser_parse_inline_table(toml_parser_t *p)
{
    toml_inline_table_t table = {0};

    if (parser_peek(p) != '{')
    {
        parser_error(p, "Expected '{' at line %zu", p->line);
        return table;
    }

    parser_advance(p);
    parser_skip_horizontal_space(p);

    while (!parser_eof(p) && !p->error_msg)
    {
        char *key;
        toml_value_t value = {0};
        char c;

        if (parser_peek(p) == '}')
        {
            parser_advance(p);
            return table;
        }

        key = parser_parse_key(p);

        if (!key)
            break;

        parser_skip_horizontal_space(p);

        if (parser_peek(p) != '=')
        {
            free(key);
            parser_error(p, "Expected '=' in inline table at line %zu",
                         p->line);
            break;
        }

        parser_advance(p);
        value = parser_parse_value(p);

        if (p->error_msg || value.type == TOML_NONE)
        {
            free(key);
            value_free(&value);
            break;
        }

        if (!inline_table_insert(&table, key, &value))
        {
            free(key);
            value_free(&value);
            parser_error(p, "Duplicate key or out of memory in inline table "
                         "at line %zu", p->line);
            break;
        }

        free(key);
        parser_skip_horizontal_space(p);
        c = parser_peek(p);

        if (c == ',')
        {
            parser_advance(p);
            parser_skip_horizontal_space(p);
        }
        else if (c != '}')
        {
            parser_error(p, "Expected ',' or '}' in inline table at line %zu",
                         p->line);
            break;
        }
    }

    if (!p->error_msg)
        parser_error(p, "Unterminated inline table at line %zu", p->line);

    inline_table_free(&table);
    return table;
}

/* ------------------------------------------------------------------------- */
/* Dotted paths and table sections                                           */
/* ------------------------------------------------------------------------- */

static toml_table_t *get_or_create_section(toml_table_t *parent,
                                           const char *key,
                                           toml_parser_t *p)
{
    toml_value_t *existing = table_find_value_mutable(parent, key);

    if (existing)
    {
        if (existing->type != TOML_INLINE_TABLE)
        {
            parser_error(p, "Table '%s' conflicts with an existing value "
                         "at line %zu", key, p->line);
            return NULL;
        }

        return (toml_table_t *)&existing->data.inline_table_val;
    }

    {
        toml_value_t value = {0};

        value.type = TOML_INLINE_TABLE;

        if (!table_insert(parent, key, &value))
        {
            value_free(&value);
            parser_error(p, "Cannot create table '%s' at line %zu",
                         key, p->line);
            return NULL;
        }
    }

    existing = table_find_value_mutable(parent, key);

    return existing
        ? (toml_table_t *)&existing->data.inline_table_val
        : NULL;
}

static toml_table_t *parser_parse_table_path(toml_parser_t *p,
                                             bool array_of_tables)
{
    toml_table_t *table = &p->root;

    parser_skip_horizontal_space(p);

    while (!parser_eof(p))
    {
        char *key = parser_parse_key(p);
        char c;

        if (!key)
            return NULL;

        parser_skip_horizontal_space(p);
        c = parser_peek(p);

        if (c == '.')
        {
            parser_advance(p);

            table = get_or_create_section(table, key, p);
            free(key);

            if (!table)
                return NULL;

            parser_skip_horizontal_space(p);
            continue;
        }

        if (c == ']')
        {
            if (array_of_tables)
            {
                toml_value_t *existing =
                    table_find_value_mutable(table, key);

                if (!existing)
                {
                    toml_value_t new_value = {0};
                    new_value.type = TOML_ARRAY;

                    if (!table_insert(table, key, &new_value))
                    {
                        free(key);
                        parser_error(p, "Cannot create array-of-tables "
                                     "at line %zu", p->line);
                        return NULL;
                    }

                    existing = table_find_value_mutable(table, key);
                }

                if (!existing || existing->type != TOML_ARRAY)
                {
                    free(key);
                    parser_error(p, "Array-of-tables conflicts with "
                                 "existing value at line %zu", p->line);
                    return NULL;
                }

                {
                    toml_value_t new_table = {0};
                    new_table.type = TOML_INLINE_TABLE;

                    if (!array_append(&existing->data.array_val,
                                      &new_table))
                    {
                        free(key);
                        parser_error(p, "Out of memory creating "
                                     "array-of-tables at line %zu", p->line);
                        return NULL;
                    }

                    table = (toml_table_t *)
                        &existing->data.array_val.values[
                            existing->data.array_val.count - 1
                        ].data.inline_table_val;
                }
            }
            else
            {
                table = get_or_create_section(table, key, p);
            }

            free(key);
            return table;
        }

        free(key);
        parser_error(p, "Expected '.' or ']' in table header at line %zu",
                     p->line);
        return NULL;
    }

    parser_error(p, "Unterminated table header at line %zu", p->line);
    return NULL;
}

static bool parser_parse_table_header(toml_parser_t *p)
{
    bool array_of_tables = false;
    toml_table_t *table;

    if (parser_peek(p) != '[')
        return false;

    parser_advance(p);

    if (parser_peek(p) == '[')
    {
        array_of_tables = true;
        parser_advance(p);
    }

    table = parser_parse_table_path(p, array_of_tables);

    if (!table)
        return false;

    if (parser_peek(p) != ']')
    {
        parser_error(p, "Expected closing ']' at line %zu", p->line);
        return false;
    }

    parser_advance(p);

    if (array_of_tables)
    {
        if (parser_peek(p) != ']')
        {
            parser_error(p, "Expected second closing ']' at line %zu",
                         p->line);
            return false;
        }

        parser_advance(p);
    }

    parser_skip_horizontal_space(p);

    if (parser_peek(p) == '#')
        parser_skip_comment(p);

    if (!parser_eof(p) && parser_peek(p) != '\n')
    {
        parser_error(p, "Unexpected content after table header at line %zu",
                     p->line);
        return false;
    }

    p->current_table = table;
    return true;
}

/* ------------------------------------------------------------------------- */
/* Key/value assignments                                                     */
/* ------------------------------------------------------------------------- */

static bool parser_parse_key_value(toml_parser_t *p)
{
    toml_table_t *table = p->current_table;
    char *key = parser_parse_key(p);
    toml_value_t value = {0};

    if (!key)
        return false;

    parser_skip_horizontal_space(p);

    if (parser_peek(p) != '=')
    {
        free(key);
        parser_error(p, "Expected '=' after key at line %zu", p->line);
        return false;
    }

    parser_advance(p);
    value = parser_parse_value(p);

    if (p->error_msg || value.type == TOML_NONE)
    {
        free(key);
        value_free(&value);
        return false;
    }

    if (!table_insert(table, key, &value))
    {
        free(key);
        value_free(&value);
        parser_error(p, "Duplicate key or out of memory at line %zu",
                     p->line);
        return false;
    }

    free(key);
    parser_skip_horizontal_space(p);

    if (parser_peek(p) == '#')
        parser_skip_comment(p);

    if (!parser_eof(p) && parser_peek(p) != '\n')
    {
        parser_error(p, "Unexpected content after value at line %zu",
                     p->line);
        return false;
    }

    return true;
}

/* ------------------------------------------------------------------------- */
/* Document parser                                                           */
/* ------------------------------------------------------------------------- */

static bool parser_parse_document(toml_parser_t *p)
{
    p->current_table = &p->root;

    while (!parser_eof(p) && !p->error_msg)
    {
        parser_skip_horizontal_space(p);

        if (parser_eof(p))
            break;

        if (parser_peek(p) == '\n')
        {
            parser_advance(p);
            continue;
        }

        if (parser_peek(p) == '#')
        {
            parser_skip_comment(p);
            continue;
        }

        if (parser_peek(p) == '[')
        {
            if (!parser_parse_table_header(p))
                return false;
        }
        else
        {
            if (!parser_parse_key_value(p))
                return false;
        }

        if (parser_peek(p) == '\n')
            parser_advance(p);
    }

    return p->error_msg == NULL;
}

/* ------------------------------------------------------------------------- */
/* Public parsing API                                                        */
/* ------------------------------------------------------------------------- */

toml_parse_result_t toml_parse_string(const char *input)
{
    toml_parse_result_t result = {0};
    toml_parser_t parser = {0};

    if (!input)
    {
        result.success = false;
        result.error_msg = string_duplicate("Input string is NULL");
        result.error_line = 1;
        return result;
    }

    parser.input = input;
    parser.len = strlen(input);
    parser.pos = 0;
    parser.line = 1;
    parser.current_table = &parser.root;

    if (!parser_parse_document(&parser))
    {
        result.success = false;
        result.error_msg = parser.error_msg
            ? parser.error_msg
            : string_duplicate("TOML parsing failed");

        result.error_line = parser.line;

        table_free(&parser.root);
    }
    else
    {
        result.success = true;
        result.root = parser.root;
        result.error_msg = NULL;
        result.error_line = 0;
    }

    return result;
}

toml_parse_result_t toml_parse_file(const char *filename)
{
    toml_parse_result_t result = {0};
    FILE *fp;
    char *content;
    long file_length;
    size_t bytes_read;

    if (!filename)
    {
        result.error_msg = string_duplicate("Filename is NULL");
        result.error_line = 0;
        return result;
    }

    fp = fopen(filename, "rb");

    if (!fp)
    {
        size_t needed = strlen(filename) + 64;
        result.error_msg = malloc(needed);

        if (result.error_msg)
            snprintf(result.error_msg, needed,
                     "Cannot open file: %s", filename);

        return result;
    }

    if (fseek(fp, 0, SEEK_END) != 0 ||
        (file_length = ftell(fp)) < 0 ||
        fseek(fp, 0, SEEK_SET) != 0)
    {
        fclose(fp);
        result.error_msg = string_duplicate("Cannot determine file size");
        return result;
    }

    if ((unsigned long)file_length >= SIZE_MAX)
    {
        fclose(fp);
        result.error_msg = string_duplicate("File is too large");
        return result;
    }

    content = malloc((size_t)file_length + 1);

    if (!content)
    {
        fclose(fp);
        result.error_msg = string_duplicate("Out of memory reading file");
        return result;
    }

    bytes_read = fread(content, 1, (size_t)file_length, fp);

    if (bytes_read != (size_t)file_length || ferror(fp))
    {
        free(content);
        fclose(fp);
        result.error_msg = string_duplicate("Error reading file");
        return result;
    }

    content[bytes_read] = '\0';
    fclose(fp);

    result = toml_parse_string(content);
    free(content);

    return result;
}

void toml_free_result(toml_parse_result_t *result)
{
    if (!result)
        return;

    table_free(&result->root);
    free(result->error_msg);

    result->error_msg = NULL;
    result->success = false;
    result->error_line = 0;
}

/* ------------------------------------------------------------------------- */
/* Public lookup helpers                                                     */
/* ------------------------------------------------------------------------- */

const toml_value_t *toml_get(const toml_table_t *table, const char *key)
{
    return table_find_value(table, key);
}

const char *toml_get_string(const toml_table_t *table, const char *key)
{
    const toml_value_t *value = toml_get(table, key);

    return value && value->type == TOML_STRING
        ? value->data.string_val
        : NULL;
}

long toml_get_integer(const toml_table_t *table, const char *key)
{
    const toml_value_t *value = toml_get(table, key);

    return value && value->type == TOML_INTEGER
        ? value->data.integer_val
        : 0;
}

long toml_get_integer_def(const toml_table_t *table,
                          const char *key, long def)
{
    const toml_value_t *value = toml_get(table, key);

    return value && value->type == TOML_INTEGER
        ? value->data.integer_val
        : def;
}

bool toml_get_boolean(const toml_table_t *table, const char *key)
{
    const toml_value_t *value = toml_get(table, key);

    return value && value->type == TOML_BOOLEAN
        ? value->data.boolean_val
        : false;
}

bool toml_get_boolean_def(const toml_table_t *table,
                          const char *key, bool def)
{
    const toml_value_t *value = toml_get(table, key);

    return value && value->type == TOML_BOOLEAN
        ? value->data.boolean_val
        : def;
}

const toml_array_t *toml_get_array(const toml_table_t *table,
                                   const char *key)
{
    const toml_value_t *value = toml_get(table, key);

    return value && value->type == TOML_ARRAY
        ? &value->data.array_val
        : NULL;
}

const toml_inline_table_t *toml_get_inline_table(const toml_table_t *table,
                                                 const char *key)
{
    const toml_value_t *value = toml_get(table, key);

    return value && value->type == TOML_INLINE_TABLE
        ? &value->data.inline_table_val
        : NULL;
}

/* ------------------------------------------------------------------------- */
/* Array helpers                                                             */
/* ------------------------------------------------------------------------- */

const toml_value_t *toml_array_get(const toml_array_t *array, size_t index)
{
    return array && index < array->count
        ? &array->values[index]
        : NULL;
}

const char *toml_array_get_string(const toml_array_t *array, size_t index)
{
    const toml_value_t *value = toml_array_get(array, index);

    return value && value->type == TOML_STRING
        ? value->data.string_val
        : NULL;
}

long toml_array_get_integer(const toml_array_t *array, size_t index)
{
    const toml_value_t *value = toml_array_get(array, index);

    return value && value->type == TOML_INTEGER
        ? value->data.integer_val
        : 0;
}

/* ------------------------------------------------------------------------- */
/* Inline table helpers                                                      */
/* ------------------------------------------------------------------------- */

const toml_value_t *toml_inline_table_get(const toml_inline_table_t *table,
                                          const char *key)
{
    size_t i;

    if (!table || !key)
        return NULL;

    for (i = 0; i < table->count; i++)
    {
        if (strcmp(table->keys[i], key) == 0)
            return &table->values[i];
    }

    return NULL;
}

const char *toml_inline_table_get_string(const toml_inline_table_t *table,
                                         const char *key)
{
    const toml_value_t *value = toml_inline_table_get(table, key);

    return value && value->type == TOML_STRING
        ? value->data.string_val
        : NULL;
}

long toml_inline_table_get_integer(const toml_inline_table_t *table,
                                   const char *key)
{
    const toml_value_t *value = toml_inline_table_get(table, key);

    return value && value->type == TOML_INTEGER
        ? value->data.integer_val
        : 0;
}

bool toml_inline_table_get_boolean(const toml_inline_table_t *table,
                                   const char *key)
{
    const toml_value_t *value = toml_inline_table_get(table, key);

    return value && value->type == TOML_BOOLEAN
        ? value->data.boolean_val
        : false;
}

/* ------------------------------------------------------------------------- */
/* Array-of-tables helper                                                    */
/* ------------------------------------------------------------------------- */

size_t toml_find_array_of_tables(const toml_table_t *root,
                                 const char *name,
                                 const toml_inline_table_t **out_tables,
                                 size_t max_out)
{
    const toml_value_t *value;
    const toml_array_t *array;
    size_t found = 0;
    size_t i;

    if (!root || !name || !out_tables || max_out == 0)
        return 0;

    value = table_find_value(root, name);

    if (!value || value->type != TOML_ARRAY)
        return 0;

    array = &value->data.array_val;

    for (i = 0; i < array->count && found < max_out; i++)
    {
        if (array->values[i].type == TOML_INLINE_TABLE)
        {
            out_tables[found++] =
                &array->values[i].data.inline_table_val;
        }
    }

    return found;
}
