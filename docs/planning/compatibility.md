# NextMUD compatibility specification

[Phase 0](execution-order.md#phase-0-research-and-specification) targets **MajorMUD
1.11p-WG3NT** on **Linux x86-64**. This first pass covers the archive, database
records and update inputs. It does not establish the result of running the old
server. No installer, DLL or game executable ran.

**Observed** means measured on the [installation media](feasibility.md#installation-media).
**Inferred** means the records support an interpretation but do not prove the
runtime behavior. **Policy** describes what NextMUD should do. Use synthetic
inputs in Git and CI. Keep the originals, extracts, private comparisons and
converted packs local. Permission to inspect is not permission to redistribute.

## Selecting the source

**Observed.** Exactly one entry in the outer ZIP matches `WCCMMUD.Z`. It uses
DEFLATE. The inner InstallShield archive has 90 entries in three directories
but only 75 distinct basenames. All ten populated definition files and the update file are at its
root. `gcvirdat/` has same-named templates for all ten definition files.

For this archive revision, offsets are zero-based and integers little-endian:

| Structure | Observed fields |
| --- | --- |
| Archive | Signature `13 5D 65 8C`; file count `u16` at 12; archive length `u32` at 18 |
| Directory table | Offset and byte length `u32` at 41 and 45; count `u16` at 49 |
| File table | Offset and byte length `u32` at 51 and 55 |
| Directory entry | File count, entry length and name length as three `u16`s; name at 6 |
| File entry | Directory index `u16` at 1; unpacked size, packed size and data offset `u32` at 3, 7 and 11; entry length `u16` at 23; name length `u8` at 29; name at 30 |

Directory entries occupied 11 bytes plus the name, file entries 43 plus the
name. The 11 selected streams decoded as [PKWARE DCL](https://github.com/madler/zlib/blob/develop/contrib/blast/blast.c)
with uncoded literals and a 4 KiB dictionary. Each reached its end marker and
matched its declared unpacked size.

**Policy.** Accept the ZIP or an extracted tree with the same relative paths.
Check bounds and cumulative expansion limits before reading or allocating.
Reject path traversal, symlinks, overlapping ranges and ambiguous names after
ASCII case folding. Never flatten directories or choose by size alone. Do not
execute or install anything. Exclude DOS, edited realms, live account files,
MajorMUD Plus and unverified supplementary overrides from this first profile.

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
   and uniqueness. Only `D` pages contain record slots. The room file has
   13,360 active `D` pages, **six fewer** than a physical flag scan suggests.
5. Starting at page byte 6, visit every complete stride. On v6, skip a zero
   two-byte usage prefix and continue to the next slot. Otherwise strip the
   prefix before decoding. Do not stop at the first hole or silently discard
   excess records after reaching the expected count.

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
| `0x470`, `0x4D8`, `0x5CC` | Floor, hidden and placed items: 385, 8,832 and 445 nonzero references, all resolved |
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

## Updates and text

**Observed.** The v5 update file has 19,378 data pages, two slots per page and
two wholly zero slots. The other 38,754 sequences cover 1 through 38,754 exactly
once. Read the `u32` sequence at 0, type at 4 and three reserved bytes at 5.
The payload at 8 is **2,012 bytes**, not the 2,024 bytes implied by Silvermere's
[logical NT layout](https://jnfisher.github.io/silvermere/docs/import#worldgroup-3x).
Every fixed-size record matched its update image byte for byte, including all
rooms. This does not establish how a changed record merges with live fields.

Text records have a `u16` part at 0, `u32` number at 16 and `u32` link at 20.
The physical database key spans the first 18 bytes. The logical `(number, part)`
key also matched uniquely across both inputs. After the fixed 24 bytes, the
four-byte pointer holds high, low and middle bytes of a logical `V` page and a
fragment index. Read the indexed 16-bit offset backwards from the page end.
Mask the high bit and use the next non-deleted offset toward the page start as
the end. Each v6 fragment starts with the next pointer; index 255 ends the chain.
Reject cycles, missing pages, overlapping ranges and out-of-bounds lengths.

Each of the 3,467 source records used one fragment with 2,000 text bytes. Every
update matched the first 2,012 bytes of its source record. Only 1,988 text bytes
fit after the fixed part. In **110** cases the first stored NUL lay beyond that
boundary. The original NT server's handling of these tails remains unknown.

**Policy.** Apply positive sequences in ascending order once. Reject gaps,
duplicates, unknown types and unmatched keys for this stock profile. Report
unsupported changes rather than guessing how to merge them. For a text update
without a stored NUL, compare the entire supplied prefix, including fixed fields.
If it matches, retain the full original text and report the short update. If it
differs, stop without replacing the previous pack. Never pad from the next slot
or infer missing content. This preservation rule is a NextMUD decision, not an
observation of the old server. Treat [other merge rules](https://jnfisher.github.io/silvermere/docs/import#patches-wccupdatdat)
as hypotheses until verified; byte equality alone cannot rule out side effects.

## World pack v1

**Draft.** `world.pack` is an indexed, read-only snapshot of the resolved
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
binary search on indexed keys. Preserve array slots within records. Length-prefix
text with a `u32` byte count rather than copying unused field capacity.

Compute the content identity over canonical records in section and key order,
not over the source files or pack bytes. Frame each section as ID and `u32`
count, then each record as `u64` length and canonical key/value bytes. Include
initial defaults, exclude indexes, checksums and container version. A layout-only
change must preserve the identity; changing a destination must change it.
Proposed digest: SHA-256 via an established implementation. Select the provider
and finish per-section field schemas before freezing v1. CRCs detect corruption,
not authenticity. Bound counts and check ranges before allocation or lookup.

## Acceptance cases

Use synthetic fixtures for every row. The private measurements above are
comparison targets for this release, not constants to substitute for decoding.

| Input | Observable result |
| --- | --- |
| Small ZIP and equivalent extracted tree, each with a populated root and empty template | Same keys and identical pack bytes, regardless of entry order |
| Truncated stream, unsafe path, duplicate root entry or invalid size | Nonzero exit, contextual diagnostic, no new pack |
| Stale control page, reversed PAT pair, shadow data page, hole before valid slot | Count each active record once; reject conflicting or out-of-range mappings |
| Two maps share a room number; a map-change exit targets the other one | Lookup selects the other map even when the current map has a matching number |
| Synthetic keys for all ten kinds, shuffled sequences, then a duplicate or gap | Process in sequence order; reject each invalid variant before publication |
| Text ending before or beyond the update boundary, then one changed prefix byte in a short update | Keep complete text; report matching short input; reject conflicting short input |
| Fragment cycle or invalid fragment offset | Bounded failure without disclosing text |
| Same definitions in a different input order, then a changed exit | Reordering preserves the pack and identity; the change alters both |
| Corrupt directory, oversized count, bad sentinel offset or changed section bytes | Reject before exposing any record or replacing the previous pack |
| Pack with no source tree; later restart with an existing save | Verify without the originals; never replay updates or reset state |

## Remaining evidence

- **Content:** Verify supplementary file precedence, text decoding, script
  directives, changed-record merges and initial door states. Compare against an
  authorized fresh NT world, not a live account database.
- **Deployment:** The [SSH choice](feasibility.md#networking-and-ssh) remains open.
  Local verification requires neither an SSH endpoint nor a public game service.

The following behavior is **unknown** for the NT release. Use an authorized
reference session to establish each result. Record the version, setup and
discrepancies, not the transcript, in Git. The brand demo is not a reference.

| Behavior | Comparison needed |
| --- | --- |
| Commands and prompts | Look, abbreviated look, empty input and invalid verb. Compare prompt placement, echo, line endings and ANSI resets. |
| Movement | Compare a blocked door, an allowed exit and a map change where both maps contain the same room number. |
| Text directives | Compare linked parts and a long block spanning the short-update boundary before and after startup. |
| Timers | Measure first tick, repeat interval and expiration with one idle and one active session. |
| Combat and spells | Hold character and equipment constant. Compare event order, resource use and outcomes across repeated trials. |
