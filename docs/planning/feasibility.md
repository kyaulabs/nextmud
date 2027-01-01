# NextMUD feasibility study

**Recommendation:** Use an explicit import command to convert operator-supplied
MajorMUD data into one indexed binary world pack. The native C++20 engine reads
the pack without emulating Worldgroup or executing the original game DLLs.
The installation contains a populated world, and independent projects document
how to read it. The largest unknown is how accurately a new engine can reproduce
rules that are not fully described by those records.

See the [development plan](execution-order.md) for phases 0–8, estimates and
acceptance checks. This study distinguishes observations from proposed design.
[Import and verification](../setup.md#import-and-verify-a-world-pack) and the
[local console](../setup.md#explore-a-world-pack) work on the stock NT data.
No comparison with the original runtime or capacity benchmark has run.

## Installation media

`local/WCCNT8PJ.ZIP` identifies itself in `FILE_ID.DIZ` as **MajorMUD 1.11p-WG3NT**.
It targets Worldgroup 3.x NT; the package does not establish a requirement for
exactly 3.30. `README.NT` warns that the database structures changed for NT.
`README.TXT` describes the automatic database update at startup.

A [read-only scan](compatibility.md#finding-records) of the embedded InstallShield
`WCCMMUD.Z` archive confirmed the header counts below by enumerating occupied
records and matching update keys. The last column excludes slot metadata and
variable text. No legacy program ran. Field meanings and runtime behavior still
need independent verification.

| Database | Contents | Records | Stored record bytes |
| --- | --- | ---: | ---: |
| `WCCMP002.VIR` | Rooms | 26,720 | 1,544 |
| `WCCITEM2.VIR` | Items | 1,950 | 1,072 |
| `WCCKNMS2.VIR` | Monster definitions | 1,101 | 756 |
| `WCCSPEL2.VIR` | Spells | 1,379 | 260 |
| `WCCSHOP2.VIR` | Shops | 178 | 504 |
| `WCCCLAS2.VIR` | Classes | 15 | 156 |
| `WCCRACE2.VIR` | Races | 13 | 126 |
| `WCCMSG2.VIR` | Messages | 3,867 | 256 |
| `WCCTEXT2.VIR` | Text blocks | 3,467 | 24 fixed plus variable text |
| `WCCACTS2.VIR` | Actions | 64 | 1,010 |
| `WCCUPDA2.DAT` | Updates | 38,754 | 2,020 |

Other entries include character, active monster, banking, gang and ownership
files (`WCCUSER2`, `WCCACMS2`, `WCCBANK2`, `WCCGANG2`, `WCCITOW2`), help and
configuration (`WCCMMHLP.MSG`, `WCCTEXT.MSG`, `WCCMMUD.MSG`), `WCCMAP01.ANS`,
operator documentation, MajorMUD Plus resources and the original DLLs. Their
presence does not establish support for importing live players or running Plus.

### Import pitfalls

- **Preserve archive paths.** `WCCMMUD.Z` contains 90 entries, including
  same-named files in different directories. The populated `WCCMP002.VIR` is
  55,734,272 bytes; the `gcvirdat` template is 24,576 bytes. Flattening the
  archive can silently replace the world with empty databases.
- **Select the active Btrieve control record.** The populated room file's first
  control record reports zero rooms. Its newer copy reports 26,720. Page sizes
  also differ across files. Do not assume one header, page size or record stride.
- **Distinguish NT from DOS.** The NT room record is 1,544 bytes, not the DOS
  layout's 1,528. Item records are 1,072 rather than 1,061. Decode fields by
  explicit offsets and widths, not by casting input to native C++ structs.
- **Respect update boundaries.** The 38,754 numbered updates each occupy 2,020
  bytes, not the 2,032 bytes in the logical NT layout. In 110 text updates the
  stored payload stops before the source terminator. [Keep the full source text](compatibility.md#updates-and-text)
  only when the supplied prefix matches. This is not a claim of NT parity.
- **Define supplementary precedence.** `local/HSE_FILES.ZIP` has 135 house files.
  All 47 names in the embedded `WCCHSE.ZIP` match entries with the same CRC,
  leaving 88 additional names. Treat those as optional and report conflicts.

## Architecture

Emulating Worldgroup would preserve dependencies on its module API, legacy
session structures and binary assumptions. An entirely new world would miss the
compatibility goal. An independent reader and engine can use the supplied world
without installing Worldgroup, Btrieve or a managed runtime.

Ship one native executable per target. Use C++20, the standard library and OS
APIs, with no framework or third-party dependency in the simulation core.
The importer and pack reader use system zlib for DEFLATE and CRC-32 and OpenSSL
`libcrypto` for SHA-256. A dynamically linked executable needs both libraries
even outside import mode. Link compiler runtime support statically where
practical and verify the actual runtime imports
on each target. Use CMake to configure the build, Ninja to build and CTest to
run tests. The server requires none of these tools at runtime.

```text
Explicit import: operator-supplied ZIP or extracted directory
    -> bounded archive and Btrieve readers
    -> apply ordered updates, validate definitions and build indexes
    -> world.pack (read-only baseline)

Local console / Telnet / SSH gateway
    -> session and terminal handling
    -> bounded command queues
    -> authoritative simulation + read-only world.pack
        -> game events -> per-client renderers -> bounded output queues
        -> committed state changes -> journal and snapshots
```

### Content and state

Run `--import` once per content revision using the same executable as the server.
Only the importer reads the original files. It leaves them unchanged and writes
`world.pack` after applying the ordered updates. This costs an extra copy of the
content but keeps archive decoding, Btrieve parsing and update processing out of
server startup. Keep the originals for reimport; the server does not need them.
Do not redistribute the originals or generated packs.

Give the [pack](compatibility.md#world-pack-v1) a format version, content
identity and section directory with offsets, lengths and checksums. Use fixed-width
fields and a defined byte order, not native C++ object layouts. Index by original keys
so rooms, exits, monsters, spells, items, shops, classes, races, messages and
scripts retain their references. Validate the version, content identity, section
bounds, indexes, checksums and references before use. Reject invalid packs
without falling back to the original files or attempting an automatic import.

Where legacy records mix definitions and live values, use the packed defaults
only when creating a world. Never reset live state on startup or reimport.

Keep accounts, characters, inventory, positions, active monsters, dropped items,
doors, quests, stock, banking, gangs and timers in NextMUD's own state. Persist
changes in a transaction journal with periodic snapshots. Record the pack's content
identity and the save schema version so incompatible changes require migration. Test
recovery after interrupted writes before trusting the server with player state.

Proposed operator layout, not files to commit:

```text
nextmud/
├── nextmud
├── nextmud.conf
├── content/
│   └── world.pack
└── state/
    ├── world.snapshot
    └── world.journal
```

Only import needs the original ZIP. The `--serve` command is still planned:

```sh
./nextmud --import ./local/WCCNT8PJ.ZIP --output ./content/world.pack
./nextmud --pack ./content/world.pack --verify
./nextmud --pack ./content/world.pack --console
./nextmud --pack ./content/world.pack --serve
```

`--verify` checks the pack without starting a world or touching saves. To change
content, import to a new path and verify it before switching the server. Retain
the previous pack and matching saves for rollback.

### Gameplay and compatibility

Data describes rooms, links, statistics, attacks, effects and scripted actions.
The engine still has to interpret those fields: targeting, command abbreviations,
movement restrictions, combat formulas, timing, progression, AI, spell effects,
transactions and quest conditions. An independent engine also needs its own
interface wherever text or behavior exists only in executable code.

Use a bounded interpreter for supported text directives, not a general scripting
runtime. Separate gameplay events from legacy terminal rendering so that modern
output and a future native client do not change game rules. Test classic behavior
before enabling enhancements. Wider internal counters and a larger session pool
do not justify changing encounter limits, progression or combat balance.

## Networking and SSH

Use nonblocking sockets (`epoll` on Linux, IOCP on Windows) rather than one
thread per player. Avoid the Linux [`select()` descriptor limit](https://man7.org/linux/man-pages/man2/select.2.html).
Start with one simulation thread owning all mutable world state. Schedule events
using a monotonic clock. Offload network I/O and disk work without acknowledging
transactions before their durability requirements are met. Profile before
introducing parallel simulation or sharding.

Telnet is a plaintext compatibility option, disabled by default on public
interfaces. Support IAC, terminal type, NAWS window sizing, echo, suppress-go-ahead,
line endings, ANSI and CP437. Test legacy client prompts, spacing, colors and
timing as well as command results.

**Open decision:** A self-contained game executable and a self-contained SSH
service are different requirements. The recommended first deployment uses a
maintained system OpenSSH gateway and a restricted local session interface.
Disable shell access and forwarding. This leaves the engine dependency-free but
requires an external service. Embedding SSH in the same executable would require
an approved, maintained SSH and cryptography dependency, licensing review and
security updates. Do not implement custom cryptography.

OpenSSH documents hybrid key exchange with `mlkem768x25519-sha256` and
`sntrup761x25519-sha512`. Its 10.6 release notes describe hybrid signatures with
`ssh-mldsa44-ed25519`. The inspected OpenSSH 10.6p2 client advertised these
algorithms. That is not a negotiated connection. Test key exchange, server host
identity, player authentication and fallback policy separately on both endpoints.

## Capacity and performance

These are proposed engineering targets, **not benchmark results**. Measure the
full deployment and record hardware, compiler, transport, player activity,
command mix, room occupancy, output rates and persistence settings.

| Measure | Initial target |
| --- | ---: |
| Simultaneous active players in one world | 1,024 |
| Sustained commands per second | 5,000 |
| Server-side command latency at p99 | Under 50 ms |
| Soak duration | 24 hours |
| Unexpected disconnects under supported conditions | 0 |
| Lost committed transactions or duplicated item transfers | 0 |

Start measurements on 2–4 modern CPU cores, 2–4 GiB RAM, SSD storage and at
least 100 Mbps connectivity. A preliminary game-process budget of 276–646 MiB
assumes 80–200 MiB indexed content, 64 MiB session buffers, 32 MiB characters,
50–200 MiB simulation state and 50–150 MiB other overhead. Measure operating
system buffers and SSH resource use separately. Do not treat this as a minimum
hardware specification.

At 1,024 players, average outbound traffic of 2 KiB/s per player is about
16.8 Mbps before protocol overhead; 5 KiB/s is about 42 Mbps. Test crowded-room
broadcasts and slow readers explicitly. Idle connections alone do not demonstrate
active multiplayer capacity.

## Research references

- [Nightmare Redux](https://github.com/syntax53/Nightmare-Redux): database editor,
  [v1.11o-and-newer field maps](https://github.com/syntax53/Nightmare-Redux/blob/master/modFieldmaps_vO.bas),
  [project notes](https://github.com/syntax53/Nightmare-Redux/blob/master/CLAUDE.md)
  and [license](https://github.com/syntax53/Nightmare-Redux/blob/master/license.txt).
- [MMUD Explorer](https://github.com/syntax53/MMUD-Explorer) and
  [MajorMUD PHP Monster Simulator](https://github.com/syntax53/MajorMUD-PHP-Monster-Sim):
  navigation, calculations and combat hypotheses. Distinguish stock from variants.
- [Exide/mm2json](https://github.com/Exide/mm2json) and
  [MBBSEmu's Btrieve documentation](https://wiki.mbbsemu.com/doku.php?id=mbbsemu:development:btrieve_file_format):
  independent extraction and physical page formats.
- [Silvermere](https://github.com/jnfisher/silvermere) and its
  [legacy import documentation](https://jnfisher.github.io/silvermere/docs/import):
  independent Rust implementation, DOS/NT layouts, patches and state separation.
  Its reported compatibility was not independently tested here.
- [OpenSSH post-quantum guidance](https://www.openssh.org/pq.html) and
  [OpenSSH 10.6 release notes](https://www.openssh.org/txt/release-10.6):
  algorithm availability, distinct from server policy or negotiation.
