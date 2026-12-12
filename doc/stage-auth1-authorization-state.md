# AUTH1 — Name authorization, not account login

The inherited competing predicates were:

```cpp
#define IS_WAITING_FOR_AUTH(ch) (!IS_NPC(ch) && (ch)->desc)
#define IS_WAITING_FOR_AUTH(ch) (!IS_NPC(ch) && (ch)->desc && get_auth_state(ch) == AUTH_ONLINE && IS_SET((ch)->pcdata->flags, PCFLAG_UNAUTHED))
```

`act_wiz.c::get_waiting_desc` is called by `new_auth.c::do_authorize` after exact AUTH_LIST lookup. Presence alone was wrong and a prefix could select a different connected body. Removed the local macro. `h/new_auth.h` delegates to `waiting_for_name_authorization`: valid named PC with pcdata, attached playing descriptor pointing back to it, ONLINE and UNAUTHED. Descriptor lookup requires the exact name. Rename, denied, already accepted, link-dead and offline entries are not online candidates. Separate offline/link-dead decisions and administrative permissions remain. Bulk lookup skips incomplete bodies. Denial snapshots the name before extraction.

Genesis and reconnect call check_auth_state; disconnect moves online names to link-dead. Boot normalizes online/link-dead to offline. After authenticated copyover restores membership, ownership and entry permission, only a flagged offline entry is brought back online. No password, account policy, credential or persistence changes. Check authorized staff `authorize` listing against a pending name, an approved player with a similar prefix, rename-pending and reconnected sessions. Use disposable identities only. No live authorization files read. State matrix is a model plus prepared shared-helper tests; actual session transitions require runtime testing.
