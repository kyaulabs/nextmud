# NextMUD repository setup

Clone [kyaulabs/nextmud](https://github.com/kyaulabs/nextmud) using the
[Quick Start](../README.md#quick-start). In an existing clone, make sure the
remote for the upstream project points to `kyaulabs/nextmud`. If you work from
a fork, keep `origin` pointed at your fork.

Install the tools below, then create a [work branch](../CONTRIBUTING.md#git-flow)
from the latest upstream `develop`. Submit changes by pull request. Do not push
directly to `main` or `develop`.

## Tools

Configure [GitHub-verified GPG signing](https://docs.github.com/en/authentication/managing-commit-signature-verification)
for the author account. Install Git, Bash, GitHub CLI, Node.js 24 with npm,
[Betterleaks](https://github.com/betterleaks/betterleaks#installation) 2.0.3 and
[git-cliff](https://git-cliff.org/docs/installation/) 2.14 or newer.
Install Commitlint if it is not already available:

```sh
npm install -g @commitlint/cli@21.2.2 @commitlint/config-conventional@21.2.2
```

Keep `commitlint.config.cjs`. Inspect `.github/hooks/` and check
`git config --get core.hooksPath` before changing the setting. Reconcile any
existing hooks; setting this path replaces Git's previous lookup location.
In each trusted clone, run:

```sh
chmod u+x .github/hooks/*
git config --local core.hooksPath .github/hooks
printf 'build: verify toolchain\n' | commitlint
git hook run pre-commit
```

## GitHub settings

Repository files do not configure collaborators, rulesets or webhooks.
Check inherited organization settings before adding repository overrides.

1. Under **Settings → General**, review visibility, enabled features, sponsorships
   and the social preview (1280 × 640). Update `.github/FUNDING.yml`,
   `.github/CODEOWNERS`, support links and security contacts. Code owners need
   write access. Enable private vulnerability reporting where available.
2. Under **Collaborators and teams**, verify that `kyaulabs-bot` has **Write**
   access to NextMUD and can open PRs and merge approved heads. Do not grant
   administrator access for routine merges.
3. Under **Actions**, allow the pinned actions used by the project. The policy
   workflow needs only read access to repository contents. Review the plan's
   [Actions billing and storage allowances](https://docs.github.com/en/billing/concepts/product-billing/github-actions)
   and artifact retention before adding builds. Cache limits are per repository;
   included storage and overage charges depend on the plan and settings.
4. Run the policy workflow on a PR before requiring its check. Configure active
   branch rulesets under **Settings → Rules**. Check that the repository plan
   supports enforcement, especially for private repositories.

| Branch | Requirements |
| --- | --- |
| `main` (default) | Signed commits, PR, one approval, `Repository policy`, merge commits only |
| `develop` | Signed commits, PR, one approval, `Repository policy`, merge or rebase |
| `release/**/*` | Signed commits and restricted creation |
| Other branches with a slash | Signed commits; exclude release branches |

Block deletion and force pushes in all four rulesets. Restrict work and release
branch exceptions to the designated maintainer and bot. Do not grant bypasses
on `main` or `develop`. Keep release branches; remove merged work branches.

## Repository policy

[Repository policy](../.github/workflows/repository-policy.yml) checks commits,
secret exposure, shell scripts, hook modes, Markdown, configuration files and
stale project links. Run these checks from the NextMUD repository root:

```sh
git fetch origin
bash .github/scripts/lint-commits.sh origin/develop HEAD
betterleaks git . --redact --no-banner
shellcheck .github/hooks/* .github/scripts/*.sh
GITHUB_REPOSITORY=$(gh repo view --json nameWithOwner -q .nameWithOwner) \
  python3 .github/scripts/check-policy.py
markdownlint-cli2 --no-modules '*.md' 'docs/**/*.md' '.github/**/*.md'
```

The metadata check needs Python 3.11+ and PyYAML. Install ShellCheck,
actionlint and markdownlint-cli2 for linting. Run `actionlint` at the project
root to check all workflows. Use the workflow's pinned versions for parity.
Dependabot checks GitHub Actions weekly; review updates before merging.

## Native tests

Use Linux x86-64 with `openat2` (kernel 5.6 or newer), a C++20 compiler,
CMake 3.20 or newer with CTest, Ninja and development files for zlib and OpenSSL
(`zlib1g-dev` and `libssl-dev` on Debian or Ubuntu). A dynamically linked build
needs `libz` for DEFLATE and CRC-32 and `libcrypto` for SHA-256, not the TLS
library. Run the same checks as the policy workflow from the repository root:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

The tests build synthetic media and exercise the command with both ZIP and
directory inputs. They do not need the original files or a network service.

## Check an installation

To check an authorized copy of MajorMUD 1.11p-WG3NT, pass the outer ZIP or its
extracted directory. The directory must contain `WCCMMUD.Z` at its root. Use
real paths, not symlinks. Do not pass the inner file itself.

```sh
./build/nextmud --import ./local/WCCNT8PJ.ZIP --check-world
./build/nextmud --import /path/to/extracted-directory --check-world
```

`--check-world` reads the [eleven databases](planning/compatibility.md#finding-records),
checks the resources and resolves room exits and references. It applies matching
stock updates once in sequence **in memory**. A changed image or conflicting
text prefix fails the check. A matching short prefix keeps the complete source
text. No mode runs installer code, extracts files to disk or touches saves.

Missing maps and unresolved text links produce warnings on standard error, not
substitutions. The [stock baseline](planning/execution-order.md#phase-1-world-pack-import-and-verification)
has 230 rooms with unavailable maps and four unresolved links. Broken exits are
errors. Keep diagnostics containing source keys private.

To isolate a failure, replace `--check-world` with one of these options:

* `--check-records` checks archive and database structure, including variable
  text and character field boundaries, without processing updates or references.
* `--check-archives` checks only the [archive layers](planning/compatibility.md#selecting-the-source),
  including selected stream lengths and ZIP CRCs.

## Import and verify a world pack

Use a private output directory you control, separate from the installation and
saves. Create it first. Do not use symlinks or run concurrent writers there.

```sh
mkdir -m 700 -p content
./build/nextmud --import ./local/WCCNT8PJ.ZIP --output ./content/world.pack
./build/nextmud --pack ./content/world.pack --verify
```

`--output` runs the world checks, writes a temporary file in the destination
directory, then reads it back and verifies it before an atomic rename. The
result is owner-readable only (`0400`). An existing destination must itself be
a valid pack. Use a new filename to keep a previous version for rollback. A
failed check leaves the old pack intact. A killed process can leave a private
`.nextmud-*.tmp` file; remove it only after confirming no import is active.

`--verify` opens the pack read-only. It checks the [format](planning/compatibility.md#world-pack-v1),
indexes, checksums, content identity and references without consulting the
originals or reapplying updates. Both commands print the same content SHA-256
for the same world. This identifies the content, not the whole file or its
publisher. Keep packs, identities and private diagnostics out of Git and uploads.

For all modes, exit status `0` means success, including warnings. Status `1`
indicates an input, verification or I/O failure and `2` means incorrect arguments.

## Explore a world pack

Use a UTF-8 terminal on Linux with glibc's CP437 `iconv` conversion available.
The console opens a verified v1 pack, not the original ZIP:

```sh
./build/nextmud --pack ./content/world.pack --console
```

By default, the console starts in the first room in pack order with a supported
path to another room and back. If no such pair exists, it starts in the first
room. This is an exploration aid, not the original character starting location.

Shortcuts are fixed, not guessed from the commands available in your session.
You can type any prefix from the indicated minimum through the full word.
For example, `l`, `lo`, `loo` and `look` all show the full room.

* Press Enter for the room name and exits. `look north` or `l n` inspects an
  accessible neighbor without moving. `exits` (`exi`) shows the same
  `Obvious exits:` list as the room view. `NONE!!!` means no exits are visible.
* `brief` (`bri`) and `quiet` (`qu`) hide descriptions when moving. `verbose`
  (`verb`) restores them. The default is `verbose`.
* Type a direction in full or use `n`, `s`, `e`, `w`, `ne`, `nw`, `se`, `sw`,
  `u` or `d`. Directions also accept `eas`, `dow` and diagonal prefixes from
  the sixth letter (`northe`, `northw`, `southe`, `southw`). `nor` and `sou`
  do not move you. Commands ignore ASCII case. Lines over 256 bytes are discarded.
* `help` (`hel` or `?`) opens the pack's menu. `help topics` lists topic headings, not every
  keyword. Try `help look` or `help set`. If an exact keyword matches several
  headings, the first one with a matching page wins. Use another keyword, a
  unique prefix or a resource ID to reach a different page. Without a menu,
  `help` lists commands and IDs. Some pages describe gameplay not yet implemented.
* `map` (`ma`) displays the room's bundled map if present. The console limits each
  help or map body to 64 KiB.
* `q`, `quit`, `x` or end of input closes the session. **`qu` and `qui` switch
  to quiet mode, not quit.** There is no account or save file. Restart to return
  to the entry point.

Without a character, only [plain exits and map changes](planning/compatibility.md#local-exploration)
are available. To practice with a level-one character, set `race` and `class`
to exact names from your pack. Case does not matter. Missing or ambiguous
names stop the console before play.

```sh
./build/nextmud --pack ./content/world.pack --console --character "$race" "$class"
```

Character sessions prefer a starting room with a return route and a door
that gives a picking bonus. If none qualifies, the default start applies.
Characters skip rooms whose level cap is below their level. If every room
excludes the character, the console reports an error.

Each new character session starts with supported doors and gates locked,
even if the pack marks them open. They look closed until opened. Waiting
or revisiting a room does not reset a lock. Quitting discards your changes.
Ordinary doors and gates with an explicit default reset count of 1 work
like those with 0. Door and gate practice still prefer the original pairs
with 0 on both sides.

* `stats` or `status` (`st`, `sta`, `stat`, `statu`) shows race, class, level,
  Intellect, Willpower, Agility, Charm, Perception and Picklocks.
  **`s` always means south.**
* `health` (`he`) shows current and maximum hit points (HP) and the percentage
  remaining. `hel` still means `help`. HP lasts for one session.
* `inventory` (`i` or `inve` and longer prefixes) lists your items and keys.
  Encumbrance includes key weight and changes as you pick up or drop items.
  It shows the percentage of capacity used, rounded down: None (0–16%, gray),
  Light (17–33%, green), Medium (34–66%, yellow) or Heavy (67–100%, red).
  Wealth stays at zero until the console supports currency.
* `keys` (`ke`) lists just your keys. Counts show copies, not remaining charges.
* `get <item>` (`g`) takes one visible, portable item. `drop <item>` (`dro`)
  leaves it in your current room. Use its full name or an unambiguous prefix.
  Fixed objects, hidden items and globally limited items cannot be taken.
  Your inventory and changes to room contents last only until you quit.
* `open <direction>` (`op`) reports a lock or opens an unlocked door or gate.
  Use `picklock <direction>` (`pi`, `pic`, `pick`, etc.) for ordinary locks
  and gates. A zero skill cannot succeed. Picking unlocks without opening.
* `use <key> <direction>` (`us`) requires a matching key in your inventory.
  For example, `use iron key w` unlocks a supported west door but leaves it
  closed. Follow with `open w`, then `w`. A finite key loses one charge on
  success and disappears after its last charge. The stock pack has no loose
  keys to pick up; the console never supplies one for practice.
* You can look through a closed gate, but not a closed door. Open either
  before walking through it. `close <direction>` (`cl`) closes it without
  relocking it. Both sides share state until you quit. Use `look` to refresh.
* `lock <direction>` (`loc`) relocks a closed, unlocked door or gate.
  `lo` still means `look`. You cannot relock an ordinary door or gate from
  a side that gives a picking bonus. Locking a key door takes no key or
  charge, but you'll need a usable key to unlock it again.
* `bash <direction>` (`bas`) uses Strength instead of Picklocks. Success
  opens an ordinary door or gate on both sides without moving you. It does
  not work on key doors. Each attempt can cost 1–3 HP, even against an
  already open door. Use `hea` to check your remaining HP. There is no
  healing yet. At zero HP the session ends; restart to create a fresh character.
* `search <direction>` (`sea`) uses Perception to find a hidden exit. `se`
  still means southeast. A failed search reveals nothing. You can try again.

With Picklocks and a south door at the default character start, retry `pi s`
until it unlocks. Try `loc s` from the bonus side, then `op s`, `s`, `cl n`,
`loc n`. If `op n` reports a lock, retry `pi n` until it unlocks, then type
`op n` and `n` to return.

To try the south door without Picklocks, check `he`, then type `bas s`.
Check `he` again after a miss. On success, type `s`, then `n` to return.

To start beside a locked gate with a picking bonus and a separate return
route, add `--practice-gate`. This changes your starting room, not your skill.

```sh
./build/nextmud --pack ./content/world.pack --console --character "$race" "$class" --practice-gate
```

For a north gate, try `l n`, then `n` to check that the gate blocks movement.
With Picklocks, retry `pi n` until it unlocks. Type `op n`, `n`, `cl s`, `l s`,
`op s`, then `s` to return. Vertical gates appear as trap doors above or below.

To practice searching instead, use `--practice-search`:

```sh
./build/nextmud --pack ./content/world.pack --console --character "$race" "$class" --practice-search
```

This starts you near a searchable passage without revealing its direction.
If the pack has no suitable starting room, the console reports an error.
After a successful search, type `look` or `exits`. The list marks the exit
as a secret passage. Use the usual direction to enter it: `s` for south,
`u` for above or `d` for below. You can walk through the passage but not look
through it. If the return is hidden, search in the opposite direction.
Discoveries last until you quit.

To start in a room with a bundled house description, use `--practice-house`:

```sh
./build/nextmud --pack ./content/world.pack --console --character "$race" "$class" --practice-house
```

Press Enter for the short view, then `l` for the full view. The house title
repeats on the first line of the description. For a south exit with a north
return, type `s`, `l n`, then `n`. If a house file is missing, the console
keeps the room name or shows `(Unnamed room)`. It never reads external files.

A character can see and inspect some exits that require a particular class,
race or level. Movement checks the character you chose. To start beside
one of these exits, add `--practice-class`, `--practice-race` or
`--practice-level`:

```sh
./build/nextmud --pack ./content/world.pack --console --character "$race" "$class" --practice-class
```

For a north exit, try `l n`, then `n`. If admitted, use `s` to return.
For a downward exit, try `l d`, then `d` and return with `u`. A denial
leaves you in the starting room. Practice never changes your race, class
or level.

The destination can also limit entry. If your level exceeds the room's cap,
you can still look inside. You'll see a warning before the room description.
To practice the arena health check, start outside an arena:

```sh
./build/nextmud --pack ./content/world.pack --console --character "$race" "$class" --practice-arena
```

For a downward entrance, type `he`, `l d`, `d`, then `u` to return. Entry
requires half your maximum HP rounded down. With 25 maximum HP, 12 is
enough and 11 is not. Low HP does not block looking in, moving between
arena rooms or leaving. Arena combat is not enabled.

Use only one practice option at a time. Each requires a character and a
suitable room. [Unsupported routes](planning/compatibility.md#local-exploration)
stay hidden. Bare `search` (items), combat, timed resets, traps, equipment
and character saves are not enabled.

On a color terminal, room titles use bright cyan, descriptions light gray,
items cyan, exits green and blocked movement bright red. The terminal palette determines
the shades. Set `NO_COLOR=1` to disable ANSI colors. Redirected output is plain
UTF-8. Keep transcripts private.

## Optional Discord notifications

Create a webhook in the destination channel under **Integrations**. In the
repository's **Settings → Webhooks**, add the Discord webhook URL with `/github`
appended, select `application/json` and subscribe only to needed events such as
pull requests and releases. Treat the URL as a secret. Check recent deliveries
and the destination channel; rotate the webhook if its URL is exposed.
