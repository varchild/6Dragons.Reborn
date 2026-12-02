/****************************************************************************
 * registry_test.c -- Isolated unit tests for the Stage 1 registry core.
 *
 * Standalone: NOT part of the main server build (C_FILES is explicit and does
 * not include this file). Compile and run separately, e.g.:
 *   c++ -x c++ -I. -o /tmp/registry_test tests/registry_test.c registry.c
 *   /tmp/registry_test
 *
 * These tests never touch live game data.
 ****************************************************************************/
#include "../h/registry.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;

#define CHECK(cond, msg) do { \
  if(!(cond)) { printf("FAIL: %s\n", msg); g_fail++; } \
  else       { printf("ok  : %s\n", msg); } } while(0)

static void test_empty(void)
{
  REGISTRY *r = NULL;
  CHECK(registry_create(&r) == REG_OK && r != NULL, "create empty");
  CHECK(registry_count(r) == 0, "empty count 0");
  CHECK(registry_finalize(r) == REG_OK, "finalize empty");
  CHECK(registry_find(r, "human") == NULL, "empty lookup not found");
  registry_destroy(r);
  registry_destroy(NULL); /* NULL-safe */
  printf("ok  : destroy empty + NULL-safe\n");
}

static void test_ids(void)
{
  CHECK(registry_id_valid("human"), "valid human");
  CHECK(registry_id_valid("shadow_knight2"), "valid shadow_knight2");
  CHECK(!registry_id_valid(""), "reject empty");
  CHECK(!registry_id_valid("Human"), "reject uppercase start");
  CHECK(!registry_id_valid("2human"), "reject digit start");
  CHECK(!registry_id_valid("hu man"), "reject space");
  CHECK(!registry_id_valid("hu-man"), "reject punctuation");
}

static void test_add_dup(void)
{
  REGISTRY *r = NULL;
  int a = 1, b = 2;
  registry_create(&r);
  CHECK(registry_add(r, "fire", &a) == REG_OK, "add fire");
  CHECK(registry_add(r, "fire", &b) == REG_ERR_DUP, "duplicate rejected");
  CHECK(registry_add(r, "Bad", &b) == REG_ERR_INVAL, "invalid id rejected");
  registry_destroy(r);
}

static void test_lookup_index(void)
{
  REGISTRY *r = NULL;
  int a = 10, b = 20, c = 30;
  REGISTRY_ENTRY *e;
  registry_create(&r);
  registry_add(r, "zeta", &a);
  registry_add(r, "alpha", &b);
  registry_add(r, "mike", &c);
  CHECK(registry_find(r, "alpha") == NULL, "lookup before finalize null");
  CHECK(registry_finalize(r) == REG_OK, "finalize");
  e = registry_find(r, "alpha");
  CHECK(e != NULL && registry_entry_payload(e) == &b, "find alpha payload");
  CHECK(registry_entry_index(e) == 0, "alpha index 0 (sorted)");
  CHECK(registry_entry_index(registry_find(r, "mike")) == 1, "mike index 1");
  CHECK(registry_entry_index(registry_find(r, "zeta")) == 2, "zeta index 2");
  CHECK(registry_find(r, "missing") == NULL, "missing not found");
  CHECK(registry_find_index(r, 99) == NULL, "index out of range null");
  CHECK(registry_add(r, "new", &a) == REG_ERR_STATE, "add after finalize rejected");
  CHECK(registry_finalize(r) == REG_ERR_STATE, "double finalize rejected");
  registry_destroy(r);
}

/* Deterministic index regardless of insertion order. */
static void test_determinism(void)
{
  REGISTRY *r1 = NULL, *r2 = NULL;
  const char *ids1[] = {"c", "a", "b"};
  const char *ids2[] = {"b", "c", "a"};
  int i;
  REGISTRY_ENTRY *e1, *e2;

  registry_create(&r1);
  registry_create(&r2);
  for(i = 0; i < 3; ++i) registry_add(r1, ids1[i], NULL);
  for(i = 0; i < 3; ++i) registry_add(r2, ids2[i], NULL);
  registry_finalize(r1);
  registry_finalize(r2);
  e1 = registry_find(r1, "c");
  e2 = registry_find(r2, "c");
  CHECK(registry_entry_index(e1) == registry_entry_index(e2),
        "deterministic index across insertion orders");
  registry_destroy(r1);
  registry_destroy(r2);
}

/* Same ID in two independent registries (separate namespaces). */
static void test_namespaces(void)
{
  REGISTRY *r1 = NULL, *r2 = NULL;
  int a = 1, b = 2;
  registry_create(&r1);
  registry_create(&r2);
  CHECK(registry_add(r1, "fire", &a) == REG_OK, "race fire");
  CHECK(registry_add(r2, "fire", &b) == REG_OK, "skill fire (separate ns)");
  registry_finalize(r1);
  registry_finalize(r2);
  CHECK(registry_entry_payload(registry_find(r1, "fire")) == &a, "r1 fire payload");
  CHECK(registry_entry_payload(registry_find(r2, "fire")) == &b, "r2 fire payload");
  registry_destroy(r1);
  registry_destroy(r2);
}

/* Growth beyond initial capacity (collision + rehash exercise). */
static void test_growth(void)
{
  REGISTRY *r = NULL;
  char id[32];
  int i, ok = 1;
  registry_create(&r);
  for(i = 0; i < 100; ++i)
  {
    snprintf(id, sizeof(id), "id%d", i);
    if(registry_add(r, id, NULL) != REG_OK) ok = 0;
  }
  CHECK(ok, "add 100 entries (growth)");
  CHECK(registry_count(r) == 100, "count 100");
  registry_finalize(r);
  for(i = 0, ok = 1; i < 100; ++i)
  {
    snprintf(id, sizeof(id), "id%d", i);
    if(registry_find(r, id) == NULL) ok = 0;
  }
  CHECK(ok, "all 100 findable after growth");
  registry_destroy(r);
}

/* Test-local FNV-1a (must match registry.c) + initial bucket calc. */
static size_t test_hash(const char *id)
{
  size_t h = (size_t)14695981039346656037ULL;
  const unsigned char *p = (const unsigned char *)id;
  while(*p) { h ^= (size_t)*p++; h *= (size_t)1099511628211ULL; }
  return h;
}
static size_t test_bucket_count(size_t count)
{
  size_t b = 16;
  while(b < count * 2) b *= 2;
  return b;
}

/* Deliberately find two valid IDs colliding on the same initial bucket. */
static void test_collision(void)
{
  REGISTRY *r = NULL;
  size_t buckets = test_bucket_count(2); /* 2 entries -> 16 buckets */
  char a[16], b[16];
  int i, found = 0;
  int pa = 111, pb = 222;
  REGISTRY_ENTRY *ea, *eb;

  /* Search valid ids id0..id999 for a colliding pair. */
  for(i = 0; i < 1000 && !found; ++i)
  {
    int j;
    snprintf(a, sizeof(a), "id%d", i);
    for(j = i + 1; j < 1000; ++j)
    {
      snprintf(b, sizeof(b), "id%d", j);
      if((test_hash(a) & (buckets - 1)) == (test_hash(b) & (buckets - 1)))
      { found = 1; break; }
    }
  }
  CHECK(found, "found a deliberate colliding pair");
  if(!found) return;

  registry_create(&r);
  CHECK(registry_add(r, a, &pa) == REG_OK, "add first colliding id");
  CHECK(registry_add(r, b, &pb) == REG_OK, "add second colliding id");
  CHECK(registry_finalize(r) == REG_OK, "finalize colliding registry");

  ea = registry_find(r, a);
  eb = registry_find(r, b);
  CHECK(ea != NULL && registry_entry_payload(ea) == &pa, "colliding id A found w/ payload");
  CHECK(eb != NULL && registry_entry_payload(eb) == &pb, "colliding id B found w/ payload");
  CHECK(ea != eb, "colliding ids are distinct entries");
  registry_destroy(r);
}

int main(void)
{
  test_empty();
  test_ids();
  test_add_dup();
  test_lookup_index();
  test_determinism();
  test_namespaces();
  test_growth();
  test_collision();
  printf("\n%s (failures=%d)\n", g_fail ? "TESTS FAILED" : "ALL TESTS PASSED", g_fail);
  return g_fail ? 1 : 0;
}