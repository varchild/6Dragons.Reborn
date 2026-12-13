# Combat 1 — Unsearing Skin

The historical and pre-change versions of `ris_damage` ended the fire/affect test with `;`. Removing that one character in `src/fight.c` makes the block conditional. Immunity still returns -1 first. Resistance subtracts one tenth, susceptibility adds one tenth, then active Unsearing Skin subtracts one fifth only for fire. Each calculation uses the current positive damage and integer division; nonpositive final damage still returns -1.

Owner checks with 100 incoming damage: no affect/fire 100; affect/non-fire 100; affect/fire 80; resistant fire with affect 90→72; susceptible fire with affect 110→88; both 90→99→80. Check 4 fire stays 4 and immunity wins. Python checks the source guard, not engine execution. No other damage formula changed.
