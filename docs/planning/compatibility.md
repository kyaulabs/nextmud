# NextMUD compatibility specification

[Phase 0](execution-order.md#phase-0-research-and-specification) targets **MajorMUD
1.11p-WG3NT** on **Linux x86-64**. This is an offline import contract, not a
claim of runtime compatibility. No installer, DLL or game executable ran.

**Observed** means measured on the [installation media](feasibility.md#installation-media).
**Documented** means described by the bundled help, not tested in play.
**Inferred** means the data supports an interpretation but does not prove it.
**Unknown** needs more evidence. **Policy** describes what NextMUD should do.
Use synthetic inputs in Git and CI. Keep the originals, extracts, private comparisons and
converted packs local. Permission to inspect is not permission to redistribute.

## Selecting the source

**Observed.** Exactly one entry in the outer ZIP matches `WCCMMUD.Z`. It uses
DEFLATE. The inner InstallShield archive has 90 entries in three directories
but only 75 distinct basenames. All ten populated definition files and the
update file are at its root. `gcvirdat/` has same-named templates for all ten
definition files. `WCCTEXT2.NU1` matched `WCCTEXT2.VIR` byte for byte.

For this archive revision, offsets are zero-based and integers little-endian:

| Structure | Observed fields |
| --- | --- |
| Archive | Signature `13 5D 65 8C`; file count `u16` at 12; archive length `u32` at 18 |
| Directory table | Offset and byte length `u32` at 41 and 45; count `u16` at 49 |
| File table | Offset and byte length `u32` at 51 and 55 |
| Directory entry | File count, entry length and name length as three `u16`s; name at 6 |
| File entry | Directory index `u16` at 1; unpacked size, packed size and data offset `u32` at 3, 7 and 11; entry length `u16` at 23; name length `u8` at 29; name at 30 |

Directory entries occupied 11 bytes plus the name, file entries 43 plus the
name. The 11 database streams decoded as [PKWARE DCL](https://github.com/madler/zlib/blob/develop/contrib/blast/blast.c)
with uncoded literals and a 4 KiB dictionary. Each reached its end marker and
matched its declared unpacked size.

**Policy.** Accept the outer ZIP or its extracted directory. In both cases
select only the root `WCCMMUD.Z`, not a recursive match. Inside it, require the
11 root streams below and the [eight resource streams](#resources). Ignore
`gcvirdat/`, `wgsdfcvt/` and unrelated files as content sources. Do not use
`WCCTEXT2.NU1` as a second input or a fallback. Exclude DOS, edited realms,
live accounts and MajorMUD Plus.

Validate names and ranges before selection. Fold only ASCII `a`–`z` to `A`–`Z`,
component by component. Reject absolute paths, traversal, symlinks, overlapping
ranges and duplicate folded paths. Never flatten directories, choose by size,
execute installer code or extract files to disk. Accept stored or DEFLATE ZIP
entries, check declared lengths and CRCs, and reject encryption and ZIP64.

The [ZIP reader](../../src/zip.cpp) supports classic single-disk archives with
sizes and CRCs in the local headers. It checks the directory and local records
before expanding the selected files. It rejects data descriptors, archive
comments and paths over 255 bytes. ZIP path components and extracted directory
entries follow the same name rules as InstallShield below. Only selected streams
are decompressed and checked against their CRCs; unrelated installer files are
not verified. The [directory reader](../../src/sources.cpp) uses Linux `openat2`
to reject symlinks throughout the source path.

The [InstallShield indexer](../../src/installshield.cpp) accepts one component
per name: 1–255 ASCII letters, digits, underscores, hyphens or periods, with no
leading period. Only the root directory has an empty name. The index holds
folded paths and stream offsets and sizes, not extracted bytes. It checks table
lengths, directory membership, collisions and overlap. The [DCL reader](../../src/dcl.cpp)
accepts only the observed uncoded literals and 4 KiB dictionary. It requires an
end code, no trailing full bytes and exactly the declared output length. A
back-reference can overlap the bytes being copied but cannot precede the output.

Bound each input file at 128 MiB, each archive at 1,024 entries and cumulative
expansion at 256 MiB, including intermediate streams. Check both declared sizes
and actual output. Stop nesting after the resource ZIPs. These are policy limits:
the measured path through `WCCMMUD.Z` (15,030,432 bytes), the 19 selected DCL
outputs (149,331,384 bytes) and nested members (25,191 bytes) totals 164,387,007
bytes. Charge the directory input for `WCCMMUD.Z` too.

## Finding records

**Observed.** The scan counted occupied slots, checked distinct keys and joined
each update to its source by kind and key. All counts agreed with the
[control records](feasibility.md#installation-media). The table gives bytes,
not C++ struct sizes. The stride includes slot metadata; the fixed size does not.

| Update type | Database | Btrieve family | Page | Fixed | Stride | Lookup key |
| ---: | --- | --- | ---: | ---: | ---: | --- |
| 1 | `WCCRACE2.VIR` | 6 | 4096 | 126 | 128 | 2-byte ID |
| 2 | `WCCCLAS2.VIR` | 6 | 4096 | 156 | 158 | 2-byte ID |
| 3 | `WCCMP002.VIR` | 6 | 4096 | 1544 | 1546 | Map and room, 4 bytes each |
| 4 | `WCCSHOP2.VIR` | 6 | 4096 | 504 | 506 | 4-byte ID |
| 5 | `WCCITEM2.VIR` | 5 | 4096 | 1072 | 1072 | 4-byte ID |
| 6 | `WCCSPEL2.VIR` | 6 | 4096 | 260 | 262 | 2-byte ID |
| 7 | `WCCKNMS2.VIR` | 6 | 1536 | 756 | 758 | 4-byte ID |
| 8 | `WCCMSG2.VIR` | 6 | 4096 | 256 | 258 | 4-byte ID |
| 9 | `WCCTEXT2.VIR` | 6 | 2048 | 24 | 30 | Number at 16, part at 0 |
| 10 | `WCCACTS2.VIR` | 6 | 4096 | 1010 | 1012 | First 30 bytes, NUL-bounded, ASCII case folded |
| — | `WCCUPDA2.DAT` | 5 | 4096 | 2020 | 2020 | 4-byte sequence |

The [MBBSEmu format notes](https://wiki.mbbsemu.com/doku.php?id=mbbsemu:development:btrieve_file_format)
and [wbtrv32 reader](https://github.com/mbbsemu/wbtrv32/blob/master/btrieve/BtrieveDatabase.cc)
provided the page interpretation. Reproduce the count as follows:

1. Read the page size at `0x08`. In the active file control record, read the
   fixed size and stride at `0x16` and `0x18`. Combine the high and low 16-bit
   words at `0x1A` and `0x1C` for the record count, `0x26` and `0x28` for page
   count. Reject invalid lengths, truncated pages and inconsistent counts.
   These offsets refer to the control page, not the start of the file.
2. For the two v5-family files, scan physical pages below the declared page
   count. Bit 7 at page byte 5 marks data. The deleted-record lists were empty;
   skip wholly zero slots, not arbitrary records with a zero key. Reject
   unsupported recovery states and nonempty deletion lists for this profile.
3. For v6, compare the two `FC` control pages using the `u32` generation at 4.
   The room file's generations 1 and 285 report 0 and 26,720 rooms respectively.
   Use the newer valid copy. Resolve each `PP` page allocation table (PAT) pair
   independently, not by always taking the same side. Reject conflicting ties.
4. On these files, PAT pairs start at physical page 2 and recur every
   `page_size / 4` pages. Each active PAT has an 8-byte header and 4-byte
   entries: high page byte, type, low byte, middle byte. Logical pages start at
   1 and continue across pairs. Check the mapped page's identity, type, range
   and uniqueness. On `D` and `V` pages, byte 1 is the type; bytes 0, 2 and 3
   give the logical page in high, low, middle order. Only `D` pages contain
   record slots. The room file has 13,360 active `D` pages, **six fewer** than
   a physical flag scan suggests.
5. Starting at page byte 6, visit every complete stride. On v6, skip a zero
   two-byte usage prefix and continue to the next slot. Otherwise strip the
   prefix before decoding. Do not stop at the first hole or silently discard
   excess records after reaching the expected count.

The [native reader](../../src/btrieve.cpp) uses the [stock layouts](../../src/btrieve.hpp)
to bound each page and slot. It requires whole pages and does not allocate by
untrusted record count. The v5 files use version byte 4 at `0x07`; `0xFFFF` at
`0x22` means recovery is required. The v5 update file has 19,619 physical pages
but declares only 19,606. Scanning the full file would go beyond the active range.

For v6, the control count at `0x26`/`0x28` is one past the last mapped logical
page, **not** a limit on physical page addresses. Require both copies of each
pair to carry the expected signature and ordinal (`u16` at 2, zero for `FC`,
starting at one for `PP`). Compare the 32-bit generations independently. Ignore
unallocated entries of type zero. Check identities for index pages (`0x80`)
but never interpret their contents as records. On any failure, discard the
result rather than recovering a different generation or emitting partial counts.

## Fixed fields

**Inferred.** The `wgsdfcvt/*.CVT` field lists describe packed layouts, not
NT offsets. For example, summing the room fields gives 1,528 bytes. Aligning
`SHORT` to 2, `LONG` to 4 and byte arrays to 1, then rounding the record up to
its largest alignment, gives 1,544. This [Worldgroup layout rule](https://github.com/jnfisher/silvermere/blob/main/crates/silvermere-types/src/records/layout.rs)
matched all ten fixed lengths. Use the measured offsets, not the host ABI.

The table identifies each definition's pack section and fixed character fields.
`offset:width × count` means consecutive, **separately bounded** fields. All
numbers here are decimal. Numeric keys start at byte 0 unless noted above.

| Type | Section | Conversion map | Character fields |
| ---: | --- | --- | --- |
| 1 | `RACE` | `WCCRACE.CVT` | 2:30, 92:6 |
| 2 | `CLAS` | `WCCCLASS.CVT` | 2:30, 94:6 |
| 3 | `ROOM` | `WCCMP001.CVT` | 261:53, 314:71 × 7, 811:13, 1092:30 |
| 4 | `SHOP` | `WCCSHOPS.CVT` | 4:40, 44:53 × 3 |
| 5 | `ITEM` | `WCCITEMS.CVT` | 173:30, 203:61 × 9 |
| 6 | `SPEL` | `WCCSPELS.CVT` | 2:30, 32:51 × 2, 140:21, 250:6 |
| 7 | `MONS` | `WCCKNMSR.CVT` | 54:30, 468:71 × 4 |
| 8 | `MESG` | `WCCMSG.CVT` | 4:82 × 3 |
| 9 | `TEXT` | `WCCTEXT.CVT` | None; [variable data](#updates-and-text) follows the fixed fields |
| 10 | `ACTN` | `WCCACTS.CVT` | 0:30, 30:80 × 11 |

**Observed.** Every listed character field had a NUL within its width. In
26,690 room names and 129,951 description lines, at least one byte **after**
the first NUL was nonzero. The 30-byte owner field at 1092 started with NUL
in all 26,720 rooms, despite nonzero tails in every one.

**Policy.** Compare update images before stripping any bytes. For each character
field require a terminator and keep only the bytes before it, including spaces.
Do not normalize line endings, transcode high bytes or send control sequences
to a terminal during import. Reject a nonempty room owner for this stock profile.

## Rooms and references

**Observed.** All 26,720 `(map, room)` pairs are unique across 17 maps, but
there are only 3,463 distinct room numbers. The [NT field map](https://github.com/jnfisher/silvermere/blob/main/crates/silvermere-types/src/records/layout.rs)
and [room field types](https://github.com/jnfisher/silvermere/blob/main/crates/silvermere-import/src/decode/room.rs)
provided candidate offsets. These are relative to the 1,544-byte logical record.

| Offset | Field and check |
| --- | --- |
| `0x000`, `0x004` | Map and room `u32`; index by both, never by filename or room alone |
| `0x105`, `0x13A`, `0x32B` | Name (53 bytes), seven description lines (71 each), map filename (13). Bound each field separately. Keep all 140 rooms with empty names. |
| `0x338`, `0x360` | Ten `u32` destination numbers and ten 16-bit exit types. A zero destination is an empty slot. |
| `0x374`, `0x39C`, `0x3B0`, `0x3D8` | Four *parallel* arrays of ten parameters, widths 4, 2, 4 and 4 bytes |
| `0x440`, `0x468`, `0x5C8` | Shop, generator and special monster: 1,643, 29 and 485 nonzero references respectively, all resolved |
| `0x470`, `0x4D8`, `0x5CC` | Floor, hidden and placed items (17, 15 and 10 `u32` slots): 385, 8,832 and 445 nonzero references, all resolved |
| `0x5B4`, `0x600` | Command text and room spell: 810 and 3,983 nonzero references, all resolved by number |

**Inferred.** For [map-change exits (type 8)](https://github.com/jnfisher/silvermere/blob/main/crates/silvermere-types/src/enums.rs),
use parameter 1 as the destination map. Otherwise use the current map. All
62,352 nonzero destinations resolve this way. Of 296 map-change exits, 68 would
fail a same-map lookup, 220 would resolve to a different existing room, and 8
name the current map. Never fall back to another map just because a key exists.
Resolution does not prove that movement is allowed.

**Policy.** Preserve slot order and original text bytes. Test CP437 rendering
separately from decoding. Keep definitions, exit parameters, placements and
initial values in the pack. Only seed mutable fields such as floor inventory,
active monsters, owners and door state when creating a world. A restart or
reimport must not reset them.

## Local exploration

**Inferred.** The [Silvermere direction and exit codes](https://github.com/jnfisher/silvermere/blob/main/crates/silvermere-types/src/enums.rs)
suggest the slot order north, south, east, west, northeast, northwest, southeast,
southwest, up and down. A local count of reverse links supports those opposite
pairs: 9,422 north/south, 9,402 east/west, 5,715 northeast/southwest, 5,190
northwest/southeast and 846 up/down. The pairs alone cannot prove the labels.

**Default policy.** The [console](../../src/explore.cpp) shows and follows a nonzero
exit only for type 0 with all four parameters zero or type 8 with only the
map parameter in use. On the stock pack this admits 56,010 ordinary exits and
288 map changes. It excludes 1,035 type 0 and eight type 8 exits with extra
parameters, as well as every other type. This is a conservative offline rule,
not proof of player permissions. A blocked direction does not reveal whether
there is a hidden, locked or otherwise unsupported exit.

**Restricted exit evidence.** The NT movement handlers for types 13 and 14
compare the first parameter with the character's class or race ID respectively.
If the first is zero, the second instead excludes one ID. Type 15 checks the
level against an inclusive minimum and maximum. Zero omits that bound.
The three handlers do not read parameter three. The exit list and directional
look treat these types as ordinary directions, even when movement fails.
These are static findings, not a live check of every message or room effect.

**Restricted exit policy.** Only character sessions list, inspect or use these
exits. Require exactly one known ID for class or race. For level, require at
least one bound, a minimum that fits `u16` and a nonnegative signed maximum.
Reject reversed ranges, a nonzero fourth parameter and self-links. Both rooms
must have permission type zero and no room spells. The opposite slot must
return by a plain type 0 exit or the same restriction with identical bounds
or IDs. Only these three types may ignore a nonzero third parameter here.

This admits 31 of 50 class directions, both race directions and 9 of 28 level
directions in the stock pack. The practice options choose the first room
with the requested supported exit type, regardless of character eligibility.
They grant no access. A failed check keeps the character in place.

**Room entry evidence.** After the exit check, the NT module's `_move_user`
passes the destination and the source room type to `_user_allowed_in_room`.
Room type is a `u16` at `0x43C`, independent of exit type. Type 2 compares
player level with an unsigned maximum at `0x464`. Zero is a cap, unlike
the open-ended level bounds on type 15 exits. The three stock type 2 rooms
have limits of 1, 1 and 3. Directional look runs the level check but shows
the room even after a warning. Movement adds a second denial and stops.

With the module's default arena setting, entry into type 5 from any other
room type requires at least half maximum HP, rounded down. Look skips this
check. Of 242 plain exits leading to the 118 stock arena rooms, only three
start outside. These are static findings, not a live server comparison.

**Room entry policy.** Apply these checks only to temporary characters,
after checking the route and before moving. Exclude rooms with a cap below
level one when choosing a character start or an ordinary practice round trip.
`--practice-arena` starts in a type 0 room outside the arena. Both sides must be spell-free,
with plain type 0 exits in opposite slots. Practice leaves HP unchanged.
The console does not model arena settings, combat, retaliation, monster
generation or recovery. Zero HP still ends the session.

**Command evidence.** The NT module branches on successive letters, ignoring
case. It assigns an action at specific word endings rather than finding a
unique prefix among available commands. For example, `s` means south, `se`
means southeast and `st` through `status` select the status display. `he`,
`br` and `c` select health, broadcast and cast, not help, brief and close.
`q` and `quit` select quit, but `qu` and `qui` select the same mode as `brief`.
The module checks `x` separately before normal dispatch. Look, directional
search and door commands reuse the same direction parser.

**Command policy.** The [console](../../src/explore.cpp) defines fixed minimum
lengths and exact aliases for [supported commands](../setup.md#explore-a-world-pack).
It keeps `stats` as an exact alias: the inspected status branch accepts `stat`
and `status` but not `stats`. It rejects unrelated suffixes even where the
module appears to accept extra letters after `verb`. These are static findings,
not a runtime check of every server or client alias. Unsupported commands do
not lend their shortcuts to other verbs. Help topics use separate lookup rules.

**Character evidence.** Static inspection of the NT module links initial
Intellect, Willpower, Agility and Charm to `u16` race fields at offsets 32,
34, 40 and 42 respectively. Race and class records each have ten parallel
`u16` ability IDs and signed 16-bit values.
The arrays start at 50 and 72 for races, 44 and 74 for classes. Ability 37
grants Picklocks. One stock race and five classes grant it. Ability 180 can
modify the skill but does not grant it.

**Character policy.** `--character` selects one race and class by unique,
case-insensitive printable ASCII names. The [level-one model](../../src/character.cpp)
uses the starting attributes with no allocation, equipment, spells or other
bonuses. Without ability 37, Picklocks is zero. Otherwise take the integer part
of `2 * (Intellect + Agility + 10) / 7`, add all signed values for 37 and 180
on both records and floor the result at zero. This models a fresh character,
not original creation restrictions or progression.

**Startup evidence.** The NT module's `_preload_and_generate_buffers` sets
parameter 1 to 2 (locked) for ordinary doors and gates during initial room
setup, even if the stored value is 0 (open). The buffer reinitialization
path can skip this step. This is static evidence, not a live comparison.

**Door policy.** Treat each temporary character session as a fresh world.
Start supported doors and gates locked. Never repeat this step on a room
visit or write it back to the pack. Future saved worlds must restore their
own state rather than apply fresh-world defaults.

Require reciprocal type 7 exits in opposite slots between distinct rooms.
Both sides must have the same stored first parameter (0 or 2). On each side,
require parameter three to be 0 or 1 and parameter four to be zero. Exclude
the pair if either room has a nonzero `u16` at `0x5FA` or `u32` at `0x600` to
avoid unsupported spell effects. The second parameter is a signed modifier
for the side in use. Of 1,604 stock directions, 1,164 qualify, including 62
stored as open.

Door and gate practice prefer a positive local modifier and an independent
plain round trip. To preserve existing starts, first consider pairs with zero
on both sides for parameter three, then pairs with an explicit 1 on either
side. Within each group use pack order.

Picking requires positive skill and a roll strictly below skill plus modifier.
The original call supplies bounds 0 and 100. NextMUD rolls uniformly from 0
to 99; the original endpoint convention is unverified. Success unlocks without
opening. Both locked and unlocked doors appear closed until opened. Only open
doors permit movement and directional inspection. Closing does not relock.
The session stores changes by the lower room ID and its direction slot, never
in the pack.

**Static reset evidence.** The NT module's `_add_exit_to_list` appends a
room, direction and byte counter to a shared queue. It requests a callback
in `300 × count` fast ticks. `_background_update_exits` takes
one entry from the front, not necessarily the one that requested the callback.
It decrements the byte first and requeues a nonzero result. The two stock
type 16 exits supply counts 0 and 2 at preload. Decrementing 0 gives 255.
Callbacks therefore need not act on exits in deadline order.

Discovering a simple passage queues one side with count 1. On ordinary doors
and gates, a successful pick, open or bash queues both sides separately.
Each side uses parameter three (`0x3B0`) with a minimum count of 1. The
stored values 0 and 1 therefore have the same effect, even on opposite sides
of a pair. This rule does not apply to the third parameter of key doors.

On expiry a passage can become hidden again. Each door or gate side with a
positive modifier skips relocking. Of the 582 supported ordinary pairs, 533
have no positive side, seven have one and 42 have two. Of 59 gate pairs, 58
have none and one has two.

**Reset policy.** Do not translate 300 ticks into a fixed wall-clock timeout.
`_background_fast` can reschedule without advancing the tick counter. Timing
and the interaction between one-sided resets and shared locks are unverified.
Keep manual changes and discoveries in the session without automatic resets.

**Gate evidence.** The NT movement routine blocks a type 11 exit when
parameter 1 is 1 (closed) or 2 (locked). Directional look follows the ordinary
sight path even when the gate is closed. Picking uses the signed second
parameter on the current side. Picking, opening and closing write states 1,
0 and 1 respectively and check the opposite exit for a matching return.
The exit list calls vertical gates trap doors. The two closed states use the
same exit label but different capitalization in the movement denial.

**Gate policy.** Only character sessions recognize reciprocal type 11 pairs
between distinct rooms with matching stored state 0 or 2. Apply the same
opposite-slot, trailing-parameter and room spell checks as for ordinary doors.
Use the door picking rule and shared session state. Do not infer key use,
timers or mixed door/gate pairs. Of 164 stock directions, 118 start locked,
including 12 stored as open. The other 46 stay hidden. `--practice-gate`
requires a locked gate with a positive picking modifier and an independent
ordinary round trip. It never falls back to a different start.

**Inventory evidence.** NT room initialization checks 17 floor slots and 15
hidden slots before adding a missing placement. The 17 signed 16-bit fields
at `0x4B4` hold floor charges; those at `0x574` count extra copies. Item
records hold the name at 173, weight at 754, type at 756, 20 ability IDs at
758, default charges at 798 and a pickup flag at 926. Type 7 uses the key
slots. The transfer routines distinguish 100 ordinary slots from 50 key slots.
A charge count of `-2` requests the definition default and `-1` skips deduction.

The NT module multiplies carried weight (including coins) by 100 before
integer division by capacity. The inventory display changes both the load
label and its foreground at 17%, 34% and 67%: gray, green, yellow, then red.

**Inventory policy.** Each character session starts empty. Initialize a room
once, retaining its floor slots. Add nonlimited placements only if absent
from both floor and hidden slots and either portable or marked with ability
138. Only display printable ASCII names. Transfer one copy at a time. Require
pickup flag 1, no global limit at offset 6 and neither ability 82 nor 83.
Use exact names before unique prefixes and reject transfers that would leave
different IDs with indistinguishable names. A failed transfer changes neither
owner. Across the stock rooms this exposes 468 slots, 58 of them portable.

Starting Strength comes from race offset 36. Base capacity is 48 times
Strength plus 36 per point above 100. Apply ability 96 as a percentage
adjustment and clamp to 1–65,535. Include keys in carried weight. Recompute
encumbrance from the current load on each inventory request. Wealth is zero;
the console does not simulate coins, equipment or encumbrance penalties.
Group copies in pickup order and wrap item and key lists at word breaks
within 79 columns. Track charges separately for each copy without displaying them.

**Key doors.** The NT key-use path matches an item ID against type 2's first
parameter and changes the second from 2 to 1. NextMUD requires a reciprocal
pair with the same key, both initially locked, zero trailing parameters and
no room spells. Require an unrestricted type 7 key with no abilities except
optional 119 and no special depletion flag. Only successful unlocking spends
a charge; the last charge removes the key. Do not pick these locks or infer
original timing or charge use on repeated attempts. Four stock directions
qualify, but no type 7 items occur in the floor, hidden or placement arrays.
Test key use with synthetic packs rather than granting a key at startup.

**Manual relocking.** The NT `lock` handler checks the local signed second
parameter for types 7 and 11. A positive value rules out locking, even if the
other side permits it. Otherwise the first parameter must be 1 (closed and
unlocked) to change to 2 (locked). Type 2 applies the same state transition
to the second parameter without checking for a key. The handler also updates
a matching reverse exit. Both open and already locked states get the same
close-first response on an eligible side.

NextMUD applies `lock` (`loc`) only to the supported pairs above. It changes
both sides in the current session and never spends a key charge. Unsupported
and undiscovered routes get the same response as missing exits. The NT
combat checks and action delays are outside the local console's scope.

**Temporary health.** At level one, take half the race's starting Vitality
(`u16` at offset 38), then add the signed 16-bit race and class HP values at
44 and 32 respectively, `(Vitality - 50) / 16` and ability 88 modifiers.
Truncate each division toward zero. This follows the NT stat calculation
without equipment, progression or temporary bonuses. NextMUD clamps the
result to 1–32,767 and starts at full HP. `health` (`he`) uses the HP-only
format and rounds the remaining percentage down. Mana is not modeled.

**Bashing evidence.** The NT directional `bash` path accepts types 7 and 11.
A roll below Strength plus the local signed picking modifier opens the pair
without moving the character. A separate roll below 25 triggers damage on
success, failure or an already open exit. The injury message refers to a
door even for a gate. The roll calls supply bounds 0 and 100 for the checks
and 1 and 4 for the damage. The original endpoints remain unverified.

**Bashing policy.** `bas` and `bash` require one direction and a supported
ordinary door or gate. Use uniform 0–99 rolls and 1–3 damage. Do not treat
non-door targets as attacks or allow bashing to bypass a key. Report damage
without displaying the health line. `health` shows the updated HP on request.
At zero HP, end the session before reading another command. This is not
the original death or recovery sequence. Combat delays, regeneration and
respawns are deferred.

**Search evidence.** The NT module computes Perception as the integer part of
`(5 * Intellect + 2 * Willpower + Charm) / 8` plus ability 77. One stock race
and no stock classes supply that modifier. A directional search checks bit
`0x2` of type 6's first parameter. A roll strictly below `max(3, Perception - 15)`
sets that direction's first parameter to `4` and schedules an exit update.
The visibility and movement checks accept `4`, but directional look tests
`0x8` instead. The background routine can restore `2`. The reset interval and
random endpoint convention are unverified. Bare search follows an item path.

The NT exit list uses a direction-specific label for a visible type 6 exit,
not the destination room name. When parameter 4 is zero, the label identifies
a secret passage and uses `above` and `below` for vertical exits. The north
and east labels have distinct capitalization. A nonzero parameter 4 can
reference a message; those exits remain unsupported.

**Search policy.** Character sessions use the signed race and class modifiers
and the same 0–99 roll as picking. Only accept type 6 with parameters
`(2, 0, 0, 0)` between distinct rooms passing the door policy's spell checks.
The opposite slot must lead back via another such passage or a plain type 0
exit. Of 1,383 stock type 6 exits, 180 have first parameter `2` and 27 meet
this narrower policy: 26 with a hidden return and one with a plain return.

Record a successful search by map, room and direction in the session, not the
pack. Do not reveal the opposite side. A miss, an unsupported exit and a
repeat search after discovery give the same response. Discoveries last until
quit; there is no timer. `--practice-search` requires a qualifying passage and
an independent plain round trip at the starting room.

**Room views.** Help bodies 20 and 38 describe directional inspection, room
verbosity and prompt modes. NextMUD starts in `verbose` and applies `brief`
only to arrivals. Enter requests a short refresh in either mode. Explicit
`look` requests the full view. Directional inspection does not move the player.
It permits ordinary movement routes, open doors and supported gates in any
state, but not discovered passages.
These are console defaults, not a full implementation of character preferences
or prompt modes.

The NT room view and `exits` command both call `_display_visible_exits`.
Use `Obvious exits:` with comma-separated directions or `NONE!!!` if there
are no visible exits. `_cmd_look` gives the same uncolored obstruction message
for ordinary and keyed doors. `_move_user` gives a different denial for key
doors and capitalizes `Closed` only for an unlocked ordinary door or gate.

**House descriptions.** The NT room display checks for `FILE DESCRIPTION`
in the first description field (`0x13A`). It passes the filename at `0x181`
and a selector at `0x1C8` to the file reader. The title pass requests one
line. The full pass starts over, so the first line appears twice. Of 136
stock room directives, 135 name `.HSE` files with empty selectors. Of these,
52 resolve to 47 bundled descriptions and 83 are missing. The remaining
directive names an `.ANS` file.

**Console policy.** Resolve only plain `.HSE` references by exact ASCII-folded
key in `DESC`. Never open a room-supplied path or consult a separate archive.
Limit each file to 64 KiB and display at most 500 lines, preserving spaces,
blank lines and an unterminated final line. For missing or unsupported files,
empty first lines or embedded NUL bytes, retain the room name or `(Unnamed room)`
and suppress the directive fields. This fallback is not verified NT behavior.
`--practice-house` selects the first resolved house with a plain round trip.
Both rooms must have zero permission type (`0x43C`) and no room spells.

**Static evidence.** The room display code in `WCCMMUD.DLL` associates the
name at `0x105` with ANSI SGR `1;36` and description lines at `0x13A` with
`0;37;40`. The exit list uses a palette entry for `0;32`. Some movement
denials use `1;31;40`. These are formatting choices in the module, not RGB
values stored in room records or proof of every runtime display mode.

**Rendering policy.** The [renderer](../../src/console.cpp) converts CP437 to
UTF-8, normalizes line endings and strips room controls before applying those
foregrounds. It leaves the background to the terminal, resets each styled
line and colors all movement denials alike. Only help and map resources may
supply their own reset, intensity and basic foreground/background SGR codes
on a color terminal. The renderer never executes text directives.

## Updates and text

**Observed.** The v5 update file has 19,378 data pages, two slots per page and
two wholly zero slots. The other 38,754 sequences cover 1 through 38,754 exactly
once. Read the `u32` sequence at 0, type at 4 and three reserved bytes at 5.
The payload at 8 is **2,012 bytes**, not the 2,024 bytes implied by Silvermere's
[logical NT layout](https://jnfisher.github.io/silvermere/docs/import#worldgroup-3x).
Every fixed-size record matched its update image byte for byte, including all
rooms. Each definition was targeted exactly once. The three reserved bytes
and all unused bytes after each fixed image were zero. This does not establish
how a changed record merges with live fields.

Text records have a `u16` part at 0, `u32` number at 16 and `u32` link at 20.
The physical database key spans the first 18 bytes. The logical `(number, part)`
key also matched uniquely across both inputs. After the fixed 24 bytes, the
four-byte pointer holds high, low and middle bytes of a logical `V` page and a
fragment index. Read the indexed 16-bit offset backwards from the page end.
Mask the high bit and use the next non-deleted offset toward the page start as
the end. Each v6 fragment starts with the next pointer; index 255 ends the chain.
Reject cycles, missing pages, overlapping ranges and out-of-bounds lengths.

The reader uses the `u16` fragment count at byte 10 and requires offsets to
stay between the 12-byte header and the backwards directory. The directory
includes a final end offset. Skip `0xFFFF` deleted entries before masking the
high bit. A live fragment may be used only once across the database. Require
exactly 2,000 body bytes and a NUL within them, but retain all bytes for the
later update comparison.

Each of the 3,467 source records used one fragment with 2,000 text bytes. Every
update matched the first 2,012 bytes of its source record. Only 1,988 text bytes
fit after the fixed part. In **110** cases the first stored NUL lay beyond that
boundary. The original NT server's handling of these tails remains unknown.

The 3,467 records form 3,267 numbers, including **number zero**. Each group
starts at part zero and has no gaps. Only part zero has nonzero links: 641 of
645 match a text number; **four do not**. Also, 3,426 bodies
contain high bytes before the first NUL. A byte count does not identify an
encoding or prove that the body is display text.

**Policy.** Require consecutive parts per number. Preserve and report unresolved
links by source key; do not follow them, substitute number zero or mistake a
zero link for a reference. Unlike a missing exit, an unresolved link is a
warning because its semantics are unknown. Keep the body opaque until verified.

Apply sequences from 1 in ascending order once. Require exactly one update per
definition. Reject gaps, repeated targets, duplicate sequences, unknown types,
unmatched keys and nonzero reserved bytes. Compare the payload against the
fixed record zero-padded to 2,012 bytes, or the first 2,012 bytes of the logical
text record. Reject any mismatch without replacing the previous pack. When the
prefix matches but the supplied **body** has no NUL, retain the full source
text and report the short update. Never pad from the next slot
or infer missing content. This preservation rule is a NextMUD decision, not an
observation of the old server. Treat [other merge rules](https://jnfisher.github.io/silvermere/docs/import#patches-wccupdatdat)
as hypotheses until verified; byte equality alone cannot rule out side effects.

The [world reader](../../src/world.cpp) requires all eleven root databases to
be populated. It indexes raw images by type and logical key, then moves each
matched image into the result once. Only after a match does it clear bytes
after each field terminator, retaining the fixed offsets for room checks.
The narrower `--check-records` command checks structure only.

## Resources

**Observed.** The following eight root streams also decoded with uncoded DCL
literals and a 4 KiB dictionary. Counts for ZIPs are individual files, not
archives. All 88 members used DEFLATE, passed CRC checks and contained ASCII
with CRLF. Of the 47 house files, 31 lacked a final CRLF. All 47 were identical
by name and bytes to files in the separate `HSE_FILES.ZIP`.

| Root stream | Section | Key | Count |
| --- | --- | --- | ---: |
| `WCCMMHLP.MSG` | `HELP` | Message identifier | 264 |
| `WCCTEXT.MSG` | `UITX` | Message identifier | 10 |
| `WCCMAP01.ANS` | `ANSI` | Basename | 1 |
| `WCCBAN.ZIP` | `DESC` | `.BAN` basename | 10 |
| `WCCEMB.ZIP` | `DESC` | `.EMB` basename | 10 |
| `WCCHSE.ZIP` | `DESC` | `.HSE` basename | 47 |
| `WCCSTA.ZIP` | `DESC` | `.STA` basename | 14 |
| `WCCSTO.ZIP` | `DESC` | `.STO` basename | 7 |

**Policy.** For the two message files, recognize a line starting with 5–8
uppercase ASCII letters or digits, one space and `{`. Take the bytes inside
the balanced braces, preserving inner braces. One `WCCTEXT.MSG` body reaches
depth two; splitting at the first `}` would truncate it. Reject deeper nesting,
unclosed bodies and duplicate keys. Require 1–65,536 bodies per message file to
bound index memory even for empty bodies. Ignore metadata outside bodies. Keep the
81 configuration entries in `WCCMMUD.MSG` out of the pack; `MESG` comes from
the database, not a `.MSG` file.

**Help lookup.** The stock `HELP` section has a menu (`HL1B0`), 131 keyword
records (`HL1T` prefix), 131 other bodies (`HL1B` prefix) and one other ID.
128 keyword records have a body with the same suffix. The console pairs only
matching suffixes. It does not infer links from neighboring records.

**Listing policy.** `help topics` orders the 131 headings by the decimal part
of the suffix, retaining letter order within each number. It shows the first
space-delimited field in its original case and the full `HL1T9999` label.
This preserves repeated names, a blank first field and unpaired titles. The
console wraps the comma-separated list between headings at 78 columns.

**Lookup policy.** Direct IDs take precedence. For an exact keyword shared by
several pages, the first matching heading in topic order with a paired body
wins. A shared keyword with no matching heading remains ambiguous. Prefixes
must identify one body across all aliases, even those not shown in the list.
Lookup folds ASCII case. Both listing and lookup skip nonprintable lists and
reject partial indexes if a list exceeds 128 bytes or the combined lists exceed
64 KiB. The renderer filters screen controls.

Require flat resource ZIPs with the indicated extensions. Use the entire member
or map as the value. Never overlay a separate archive or open a path supplied
by a room. Eight distinct folded map names occur: 26,490 rooms match the
bundled map and 230 do not. Report missing maps, keep the references and omit
the unavailable display rather than substituting the bundled map.

## World pack v1

**Policy.** `world.pack` is an indexed, read-only snapshot of the resolved
content. The importer writes explicit little-endian fields without native
padding. All offsets below are in bytes. No archive paths, timestamps, private
accounts or live saves belong in the pack.

| Header offset | Field |
| ---: | --- |
| 0 | Eight ASCII bytes `NMUDPACK` |
| 8 | `u32` format version, initially 1 |
| 12 | `u32` section count |
| 16 | `u64` total file size |
| 24 | `u32` CRC-32 of the directory, using the ZIP convention |
| 28 | `u32` reserved, zero |
| 32 | 32-byte content identity |

The directory starts at 64. Each 32-byte entry holds a four-byte ASCII section
ID, `u32` record count, `u64` file offset, `u64` section length, `u32` section
CRC-32 and four zero bytes. Sort by section ID. Store sections contiguously in
that order immediately after the directory. Reject unknown versions, duplicate
or unknown IDs, missing required sections, gaps, overlaps and trailing bytes.

Each section begins with `count + 1` section-relative `u64` offsets. The first
is the index size, the last is the section length. Consecutive offsets delimit
one record. Require strictly increasing offsets and keys. For example, `ROOM`
records start with `u32 map, u32 room`, sorted numerically by that pair. Use
binary search on indexed keys. Preserve array slots within records.

Require exactly `ACTN ANSI CLAS DESC HELP ITEM MESG MONS RACE ROOM SHOP SPEL
TEXT UITX`, in that order. An empty section still has one offset, 8. Encode a
byte string as `u32 length` then exactly that many bytes, without a terminator.
The indexed bytes of each record are its canonical representation:

- For the nine fixed-only definitions, traverse the logical record in offset
  order. Replace each [character field](#fixed-fields) with a byte string.
  Retain every other span at its specified width, including unknown bytes and
  initial defaults. The key occurs only once. Compare numeric keys as unsigned
  integers; compare `ACTN` by the ASCII-folded first string, keeping its spelling.
- For `TEXT`, write `u32 number, u16 part`, the 14 bytes at offsets 2–15,
  `u32 link`, then the body before its first NUL as a byte string. Require the
  NUL within the 2,000 source bytes. Do not store Btrieve pointers.
- For each [resource](#resources), write the folded key and the value as two
  byte strings. Compare string keys by unsigned bytes, shorter prefix first.
  Reject folded collisions within a section. Never use a locale for comparison.

The [reader](../../src/pack.cpp) accepts packs up to 256 MiB and at most
65,536 records per section. Check counts and ranges before allocation. Require
exact consumption of each record. A string from a NUL-terminated field cannot contain NUL or reach its
source width. Reject invalid checksums, identity mismatches and unresolved
[room references](#rooms-and-references) before use, except for missing maps.
Keep the warning policy for text links. Compute separate CRC-32 values for the
directory and each complete section including its index. CRCs check corruption,
not authenticity.

Compute SHA-256 over sections in the order above. Feed each ID and `u32` count,
then each record's `u64` length and canonical bytes in key order. Include empty
sections. Exclude the header, directory, indexes and update history. A layout-only
change must reproduce this same stream. Increment the format version for an
incompatible layout and reject unsupported versions. The importer and verifier
use the system OpenSSL `libcrypto` EVP API. The digest identifies content, not
its authenticity.

**Synthetic framing check.** Include all sections but only one record: `TEXT`
number 7, part 0, all other fixed fields zero and body `XY` (two ASCII bytes).
This tests the container, not stock completeness. The record is 30 bytes,
its offsets are 16 and 46, and its section CRC is `96b88423`. The file is 662
bytes with directory CRC `be62ef9f`. The 150-byte identity stream hashes to
`2d3c33fe48ea4f5536425696499df88268b96c97ffcd27f91136cae773d83541`.

## Acceptance cases

Use synthetic fixtures for every row. The private measurements above are
comparison targets for this release, not constants to substitute for decoding.

| Input | Observable result |
| --- | --- |
| Small ZIP and equivalent extracted tree, each with a populated root and empty template | Same keys and identical pack bytes, regardless of entry order |
| Truncated stream, unsafe path, duplicate root entry or invalid size | Nonzero exit, contextual diagnostic, no new pack |
| DCL back-reference before output, valid streams exceeding the combined budget, or corrupt nested CRC | Stop at the offending layer without publishing |
| `--import` with `--check-archives` on a ZIP and its extracted tree, then a symlink or duplicate root | Both valid inputs yield identical files; reject unsafe variants without writing output |
| Wrong v5 control flags, page count beyond EOF, partial page, or extra live slot | Reject inconsistent input without returning partial records |
| Stale control page, reversed PAT pair, shadow data page, hole before valid slot | Count each active record once; reject conflicting or out-of-range mappings |
| One record per fixed layout with nonzero bytes after each NUL, then a field missing its NUL | Ignore tails only after image comparison; reject the unterminated field without borrowing a byte from its neighbor |
| Two maps share a room number; a map-change exit targets the other one | Lookup selects the other map even when the current map has a matching number |
| Synthetic keys for all ten kinds, shuffled sequences, then a duplicate or gap | Process in sequence order; reject each invalid variant before publication |
| Text ending before or beyond the update boundary, then one changed prefix byte in a short update | Keep complete text; report matching short input; reject conflicting short input |
| Fragment cycle or invalid fragment offset | Bounded failure without disclosing text |
| Text number zero, consecutive parts, a missing link and a missing map | Keep zero and all parts; report both unresolved references without substitution |
| Nested braces in a UI message; same key in help; high bytes in a map; five nested ZIPs including a final line without CRLF | Preserve body boundaries, section keys and original bytes; ignore external overrides |
| Synthetic framing check above, then a different container version | Match both CRCs and identity; reject the unsupported version |
| Same definitions in a different input order, then a changed exit | Reordering preserves the pack and identity; the change alters both |
| Corrupt directory, oversized count, bad sentinel offset or changed section bytes | Reject before exposing any record or replacing the previous pack |
| Pack with no source tree; later restart with an existing save | Verify without the originals; never replay updates or reset state |

## Remaining evidence

- **Content:** The embedded resources take precedence by policy only. Verify
  original override behavior, text decoding, changed-record merges and initial
  door states against an authorized fresh NT world, not a live account database.
- **Deployment:** The [SSH choice](feasibility.md#networking-and-ssh) remains open.
  Local verification requires neither an SSH endpoint nor a public game service.

Help references below are one-based body positions in the 1.11p-WG3NT
`WCCMMHLP.MSG` **before sorting**. These are comparison targets, not runtime
observations. Use an authorized session on that build. Record version, setup and
discrepancies, not transcripts, in Git. The brand demo is not a reference.

| Behavior | Evidence | Comparison needed |
| --- | --- | --- |
| Commands | Static: [fixed shortcuts](#local-exploration) for supported actions. Help 20 describes directional look. | Check remaining verbs, client aliases and context-dependent dispatch |
| Prompts | Documented, help 38: status modes change the prompt; full mode adds room information on Enter | Compare empty input in each mode, echo, line endings and ANSI resets |
| Movement | Inferred from exit keys above; permission unknown | Try a blocked door, an allowed exit and a map change with a same-number room |
| Text directives | Unknown: body encoding, conditions, actions and link traversal | Compare linked parts and a long block across the short-update boundary before and after startup |
| Timers | Documented, help 202 and 206: five-second exit delay and 20-second minimum for rest or meditation bonuses | Measure first tick, repetition and interruption by movement or combat |
| Combat and spells | Documented, help 50: strength affects attacks and damage; exact formulas and spell order unknown | Vary only strength across repeated trials; compare hit rate, damage, spell cost and event order |
