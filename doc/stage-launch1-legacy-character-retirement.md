# Launch 1 — entry and identity boundaries

A. `account_menu.c` authenticates and selects; `genesis.c` creates via PLAYER_LOAD_NEW, reservation and checked create-only publication. `save.c` PLAYER_LOAD_ACCOUNT and `copyover.c` require the authenticated session and ownership. `comm.c` reconnect retains both incoming and link-dead ownership checks. `new_auth.c` owns modern rename. Account password changes remain in menu P.

B. NPC creation, mobile/pet loading, transformations and Companion regression do not allocate login accounts. Staff switching uses the original descriptor owner. No ownership requirement was added to generic entity allocation.

C. Staff commands remain registered. `pcrename` requires complete ownership and delegates to the account transaction. `destroy` cannot initiate a new deletion of an unassociated record. Administrative inspection and account diagnostics remain distinct from player admission.

D. Removed the delete-before-save rename branch, character password command implementation, reconnect password copy and unauthenticated connection takeover. The password command now directs players to the account menu. No existing record was altered.

E. LOGIN_UNASSOCIATED is also the blank state during creation. Keep the enum, offline record inspection, shared loading and pending transaction recovery. A valid account does not confer rights over an unrelated character. Test new/selected/reconnected characters, a synthetic unassociated refusal, ordinary NPC/pet creation, staff switch/return, Companion and authorization on a disposable instance.
