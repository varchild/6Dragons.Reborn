# Persistence 4 — checked publication

Baseline direct-call inventory by responsibility (overlapping categories; see `rg -n 'save_char_obj\s*\(' src -g '*.c'`):

- Periodic/best effort: update char_update, comm game_loop, act_info look, color, fight damage/attacker/killer, skills, crafts, rewards, custom and dragon form updates.
- Player requests/progression: player glory_add/do_glory, whois email, act_info password, companion, skills, crafting and ship changes. Explicit manual save and account menu quit already check results.
- Equipment/economy/ownership: act_obj get/put/drop/give/damage/resize, handler equip, bank, boards auction, misc empty, magic transport, ships, clan/city/hometown membership and mud_comm script changes. Multi-party changes are not atomic.
- Administrative and identity: act_wiz bodybag/immortalize/restore/freeze/hell/unhell/pcrename/life/boost/lair, build mset/vassign, new_auth check_auth_state/authorize. Account creation and checked rename use separate checked paths; destructive legacy denial and staff rename need a larger transaction boundary.
- Extraction/death: fight raw_kill, disconnects and authorization denial. Quit and copyover already require successful publication. Shutdown: act_wiz reboot/shutdown, update reboot_check and Windows service termination in comm main.

Manual required saves precede shutdown markers, skill sorting and shutdown announcements. Explicit nosave remains an intentional bypass. Scheduled reboot defers for 60 seconds after a refusal. Stopping an auction still precedes required saves. Glory and Companion report unconfirmed in-memory changes; they do not undo mutations. The previous primary remains in place on pre-publication failure, not necessarily after directory sync failure. No ambiguous slot fallback; slots 39/95 still block ambiguous L records.

The harness simulates creation, write, flush, sync, close, rename and directory failure at the production decision boundary. It does not inject real OS failures. Owner: repeat with disposable storage and verify temporary cleanup, previous primary, retry, failed reboot refusal and no success messages. No live fault injection.
