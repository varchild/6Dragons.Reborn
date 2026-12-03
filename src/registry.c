/****************************************************************************
 * registry.c -- Generic stable-ID registry core (Stage 1, additive).
 *
 * See registry.h for the API contract and lifecycle. This file intentionally
 * depends only on the C/C++ standard library so it can be reused by future
 * race/class/skill/trait/capability/attack registries without pulling in
 * mud.h or any gameplay system.
 ****************************************************************************/
#include "h/registry.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h> /* SIZE_MAX */

struct registry_entry_t
{
  char   *id;       /* owned copy of the stable ID */
  void   *payload;  /* caller-owned, never freed by the registry */
  size_t  index;    /* runtime index, valid only after finalize */
};

struct registry_t
{
  REGISTRY_ENTRY **entries; /* dynamic array of entry pointers */
  size_t           count;
  size_t           capacity;
  /* Hash table: open addressing, stores entry pointers keyed by id hash. */
  REGISTRY_ENTRY **buckets;
  size_t           bucket_count; /* power of two, 0 until finalize */
  bool             finalized;
};

/* Initial / growth capacities (small, dynamic; no fixed ceiling). */
#define REG_INIT_CAP     8
#define REG_INIT_BUCKETS 16

/* FNV-1a hash over the full ID string. */
static size_t registry_hash(const char *id)
{
  size_t h = (size_t)14695981039346656037ULL;
  const unsigned char *p = (const unsigned char *)id;

  while(*p)
  {
    h ^= (size_t)*p++;
    h *= (size_t)1099511628211ULL;
  }
  return h;
}

bool registry_id_valid(const char *id)
{
  const unsigned char *p;

  if(id == NULL || id[0] == '\0')
    return false;
  /* First char must be a lowercase letter. */
  if(id[0] < 'a' || id[0] > 'z')
    return false;
  for(p = (const unsigned char *)id + 1; *p; ++p)
  {
    if(!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_'))
      return false;
  }
  return true;
}

reg_status registry_create(REGISTRY **out)
{
  REGISTRY *reg;

  if(out == NULL)
    return REG_ERR_INVAL;
  *out = NULL;

  reg = (REGISTRY *)calloc(1, sizeof(*reg));
  if(reg == NULL)
    return REG_ERR_NOMEM;

  reg->entries = (REGISTRY_ENTRY **)malloc(REG_INIT_CAP * sizeof(REGISTRY_ENTRY *));
  if(reg->entries == NULL)
  {
    free(reg);
    return REG_ERR_NOMEM;
  }
  reg->capacity = REG_INIT_CAP;
  reg->count = 0;
  reg->bucket_count = 0;
  reg->buckets = NULL;
  reg->finalized = false;

  *out = reg;
  return REG_OK;
}

void registry_destroy_with_payload(REGISTRY *reg,
                                   void (*free_payload)(void *))
{
  size_t i;

  if(reg == NULL)
    return;

  for(i = 0; i < reg->count; ++i)
  {
    if(free_payload != NULL && reg->entries[i]->payload != NULL)
      free_payload(reg->entries[i]->payload);

    free(reg->entries[i]->id);
    free(reg->entries[i]);
  }

  free(reg->entries);
  free(reg->buckets);
  free(reg);
}

void registry_destroy(REGISTRY *reg)
{
  registry_destroy_with_payload(reg, NULL);
}

/* Internal: linear duplicate check (pre-finalize only; small n). */
static bool registry_has_id(const REGISTRY *reg, const char *id)
{
  size_t i;

  for(i = 0; i < reg->count; ++i)
    if(strcmp(reg->entries[i]->id, id) == 0)
      return true;
  return false;
}

reg_status registry_add(REGISTRY *reg, const char *id, void *payload)
{
  REGISTRY_ENTRY *e;

  if(reg == NULL || id == NULL)
    return REG_ERR_INVAL;
  if(reg->finalized)
    return REG_ERR_STATE;
  if(!registry_id_valid(id))
    return REG_ERR_INVAL;
  if(registry_has_id(reg, id))
    return REG_ERR_DUP;

  if(reg->count == reg->capacity)
  {
    size_t newcap;
    size_t bytes;
    REGISTRY_ENTRY **grown;

    /* Guard capacity doubling against overflow. */
    if(reg->capacity > SIZE_MAX / 2)
      return REG_ERR_NOMEM;
    newcap = reg->capacity * 2;

    /* Guard multiplication by element size against overflow. */
    if(newcap > SIZE_MAX / sizeof(REGISTRY_ENTRY *))
      return REG_ERR_NOMEM;
    bytes = newcap * sizeof(REGISTRY_ENTRY *);

    grown = (REGISTRY_ENTRY **)realloc(reg->entries, bytes);
    if(grown == NULL)
      return REG_ERR_NOMEM; /* existing allocation untouched */
    reg->entries = grown;
    reg->capacity = newcap;
  }

  e = (REGISTRY_ENTRY *)calloc(1, sizeof(*e));
  if(e == NULL)
    return REG_ERR_NOMEM;

  e->id = (char *)malloc(strlen(id) + 1);
  if(e->id == NULL)
  {
    free(e);
    return REG_ERR_NOMEM;
  }
  strcpy(e->id, id);
  e->payload = payload;
  e->index = (size_t)-1; /* assigned at finalize */

  reg->entries[reg->count++] = e;
  return REG_OK;
}

/* qsort comparator: lexicographic by id. */
static int registry_cmp_entry(const void *a, const void *b)
{
  const REGISTRY_ENTRY *ea = *(const REGISTRY_ENTRY *const *)a;
  const REGISTRY_ENTRY *eb = *(const REGISTRY_ENTRY *const *)b;

  return strcmp(ea->id, eb->id);
}

/* Internal: rebuild hash table from the (sorted) entry array. */
static reg_status registry_build_index(REGISTRY *reg)
{
  size_t buckets, i, bytes;

  /* Guard count*2 against overflow. */
  if(reg->count > SIZE_MAX / 2)
    return REG_ERR_NOMEM;

  buckets = REG_INIT_BUCKETS;
  /* Double until power-of-two bucket count exceeds 2*count (load <= 0.5),
   * guarding each doubling against overflow. */
  while(buckets < reg->count * 2)
  {
    if(buckets > SIZE_MAX / 2)
      return REG_ERR_NOMEM; /* cannot grow to a representable power of two */
    buckets *= 2;
  }

  /* Guard multiplication by element size against overflow. */
  if(buckets > SIZE_MAX / sizeof(REGISTRY_ENTRY *))
    return REG_ERR_NOMEM;
  bytes = buckets * sizeof(REGISTRY_ENTRY *);

  reg->buckets = (REGISTRY_ENTRY **)calloc(1, bytes);
  if(reg->buckets == NULL)
    return REG_ERR_NOMEM;
  reg->bucket_count = buckets;

  for(i = 0; i < reg->count; ++i)
  {
    size_t slot = registry_hash(reg->entries[i]->id) & (buckets - 1);

    while(reg->buckets[slot] != NULL)
      slot = (slot + 1) & (buckets - 1); /* linear probing */
    reg->buckets[slot] = reg->entries[i];
    reg->entries[i]->index = i;
  }
  return REG_OK;
}

reg_status registry_finalize(REGISTRY *reg)
{
  reg_status st;

  if(reg == NULL)
    return REG_ERR_INVAL;
  if(reg->finalized)
    return REG_ERR_STATE;

  /* Sort by ID so runtime indexes are independent of insertion order. */
  qsort(reg->entries, reg->count, sizeof(REGISTRY_ENTRY *), registry_cmp_entry);

  st = registry_build_index(reg);
  if(st != REG_OK)
  {
    /* Roll back so the registry stays usable (unfinalized). */
    free(reg->buckets);
    reg->buckets = NULL;
    reg->bucket_count = 0;
    return st;
  }
  reg->finalized = true;
  return REG_OK;
}

size_t registry_count(const REGISTRY *reg)
{
  return reg == NULL ? 0 : reg->count;
}

REGISTRY_ENTRY *registry_find(REGISTRY *reg, const char *id)
{
  size_t slot;

  if(reg == NULL || id == NULL || !reg->finalized || reg->bucket_count == 0)
    return NULL;

  slot = registry_hash(id) & (reg->bucket_count - 1);
  while(reg->buckets[slot] != NULL)
  {
    if(strcmp(reg->buckets[slot]->id, id) == 0) /* full compare, not just hash */
      return reg->buckets[slot];
    slot = (slot + 1) & (reg->bucket_count - 1);
  }
  return NULL; /* unambiguous not-found */
}

REGISTRY_ENTRY *registry_find_index(REGISTRY *reg, size_t index)
{
  if(reg == NULL || !reg->finalized || index >= reg->count)
    return NULL;
  return reg->entries[index];
}

const char *registry_entry_id(const REGISTRY_ENTRY *e)
{
  return e == NULL ? NULL : e->id;
}

void *registry_entry_payload(const REGISTRY_ENTRY *e)
{
  return e == NULL ? NULL : e->payload;
}

size_t registry_entry_index(const REGISTRY_ENTRY *e)
{
  return e == NULL ? (size_t)-1 : e->index;
}