/****************************************************************************
 * registry.h -- Generic stable-ID registry core (Stage 1, additive).
 *
 * Provides identity, dynamic storage, hash-based lookup, deterministic
 * runtime-index assignment, and validation ONLY. It intentionally contains
 * no gameplay fields (no skill levels, race abilities, combat stats, etc.).
 * Type-specific definitions and relationships belong to future layers.
 *
 * Runtime indexes are transient implementation details, never persisted.
 ****************************************************************************/
#if !defined(REGISTRY_H)
#define REGISTRY_H

#include <stddef.h>
#include <stdbool.h>

/* Opaque registry and entry handles. */
typedef struct registry_t REGISTRY;
typedef struct registry_entry_t REGISTRY_ENTRY;

/* Status codes: distinguishable enough for callers to report diagnostics. */
typedef enum
{
  REG_OK = 0,
  REG_ERR_INVAL,      /* invalid argument / invalid stable ID syntax */
  REG_ERR_DUP,        /* duplicate stable ID within this registry */
  REG_ERR_STATE,      /* invalid lifecycle operation (e.g. add after finalize) */
  REG_ERR_NOMEM,      /* allocation failure */
  REG_ERR_NOTFOUND    /* reserved status code; not returned by the
                       * pointer-returning lookup functions (they return
                       * NULL for not-found). Retained for future callers. */
} reg_status;

/*
 * Lifecycle:
 *   registry_create()  -> empty, unfinalized registry
 *   registry_add()     -> append entries (rejected after finalize)
 *   registry_finalize()-> sort by ID, assign deterministic runtime indexes
 *   registry_find_*()  -> lookups (valid only after finalize)
 *   registry_destroy()   -> free everything; NULL is a safe no-op
 *
 * Rules:
 *  - Add after finalize: REG_ERR_STATE.
 *  - Finalize twice: REG_ERR_STATE (a finalized registry is immutable).
 *  - Lookup before finalize: registry_find()/registry_find_index() return
 *    NULL (these functions return pointers, not status codes).
 *  - Destroy empty / already-destroyed (NULL): safe no-op.
 *  - Create on a non-NULL *out: caller must pass a fresh pointer.
 *
 * Lookup return values:
 *  - registry_find(reg, id): NULL if reg/id is NULL, if not finalized, or
 *    if the id is not present; otherwise the matching entry.
 *  - registry_find_index(reg, i): NULL if not finalized or i out of range.
 *
 * Ownership:
 *  - The registry copies the stable ID string on add; the caller keeps
 *    ownership of the passed id and of payload (registry never frees payload).
 *  - payload is an opaque, caller-owned pointer stored for future type layers.
 *  - Lookups return REGISTRY_ENTRY* that stays valid until registry_destroy()
 *    (the registry is immutable after finalize, so entries never move).
 */

/* Create an empty registry. *out is set on success. */
reg_status registry_create(REGISTRY **out);

/* Destroy a registry (NULL-safe). */
void registry_destroy(REGISTRY *reg);

/*
 * Destroy a registry and release each non-NULL payload using free_payload.
 * Works for finalized and unfinalized registries.
 */
void registry_destroy_with_payload(REGISTRY *reg,
                                   void (*free_payload)(void *));

/*
 * Add an entry with a stable ID and opaque payload.
 * id must be non-NULL, valid per the ID rules, and unique within reg.
 * payload may be NULL.
 */
reg_status registry_add(REGISTRY *reg, const char *id, void *payload);

/* Validate a stable ID's syntax (lowercase letter start; [a-z0-9_]). */
bool registry_id_valid(const char *id);

/*
 * Finalize: sort entries lexicographically by ID and assign runtime indexes
 * 0..n-1. After finalization the registry is immutable. Idempotency: a
 * second call returns REG_ERR_STATE.
 */
reg_status registry_finalize(REGISTRY *reg);

/* Number of entries (valid before or after finalize). */
size_t registry_count(const REGISTRY *reg);

/* Lookup by stable ID. Returns entry or NULL (missing / pre-finalize). */
REGISTRY_ENTRY *registry_find(REGISTRY *reg, const char *id);

/* Lookup by runtime index (valid only after finalize). NULL if out of range. */
REGISTRY_ENTRY *registry_find_index(REGISTRY *reg, size_t index);

/* Accessors for an entry. */
const char *registry_entry_id(const REGISTRY_ENTRY *e);
void       *registry_entry_payload(const REGISTRY_ENTRY *e);
size_t      registry_entry_index(const REGISTRY_ENTRY *e);

#endif /* REGISTRY_H */