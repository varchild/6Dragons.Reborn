# 7D — sparse registry consumers

Class and race staff selectors now parse numeric identifiers without atoi overflow. Check registered IDs and preserve the class high-water bound. Named lookups continue across holes. `do_finger` validates race and each displayed class independently; missing entries render Unknown, not the next occupied slot. No registry allocation or identity changes.

Owner fixtures: a gap before a registered entry, an unused placeholder, absent secondary, malformed third class, huge numeric input and a valid named selector. Check no accidental write and unchanged normal display.
