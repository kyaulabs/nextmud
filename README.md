<h1 align="left">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="brand/01-Marks/dark/logo.svg">
    <source media="(prefers-color-scheme: light)" srcset="brand/01-Marks/light/logo.svg">
    <img src="brand/01-Marks/light/logo.svg" alt="NextMUD" width="340">
  </picture>
</h1>

[https://kyaulabs.com/](https://kyaulabs.com/)

[![Contributor Covenant](https://img.shields.io/badge/contributor%20covenant-2.1-4baaaa.svg?logo=open-source-initiative&logoColor=4baaaa)](CODE_OF_CONDUCT.md) &nbsp; [![Conventional Commits](https://img.shields.io/badge/conventional%20commits-1.0.0-fe5196?style=flat&logo=conventionalcommits)](https://www.conventionalcommits.org/en/v1.0.0/) &nbsp; [![GitHub](https://img.shields.io/github/license/kyaulabs/nextmud?logo=creativecommons)](LICENSE) &nbsp; [![Betterleaks](https://img.shields.io/badge/protected%20by-betterleaks-blue?logo=git&logoColor=seagreen&color=seagreen)](https://github.com/betterleaks/betterleaks)\
[![Semantic Versioning](https://img.shields.io/github/v/release/kyaulabs/nextmud?include_prereleases&logo=semver&sort=semver)](https://semver.org) &nbsp; [![Discord](https://img.shields.io/discord/88713030895943680?logo=discord&color=blue&logoColor=white)](https://discord.gg/DSvUNYm)

## About

NextMUD is a C++20 multiplayer engine in development for operator-supplied
MajorMUD 1.11p Worldgroup NT data. The importer converts the original files into
an indexed, read-only world pack without running the installer or game DLLs.

**Status:** Phase 2. You can [import and verify a world pack](docs/setup.md#import-and-verify-a-world-pack)
on Linux and [explore it locally](docs/setup.md#explore-a-world-pack). The
console supports basic movement and optional level-one characters who can
carry items, use keys, pick locks, bash or relock doors and gates, and search for hidden exits.
Saves and multiplayer are not yet available.

* [Quick Start](#quick-start)
* [Included Files](#included-files)
* [Prerequisites](#prerequisites)
* [Contributor Checklist](#contributor-checklist)
* [Documentation](#documentation)
* [Attribution](#attribution)

## Quick Start

Clone NextMUD with the GitHub CLI:

```sh
gh repo clone kyaulabs/nextmud
cd nextmud
```

Start with the [development plan](docs/planning/execution-order.md). To contribute,
follow the [repository setup guide](docs/setup.md) and create a [work branch](CONTRIBUTING.md#git-flow)
from `origin/develop`.

## Included Files

* `src/` imports ZIP, InstallShield and Btrieve data and provides the pack reader and local console.
* `tests/` builds synthetic archives, databases and world data. No game files are needed.
* `docs/planning/` contains the feasibility study, development phases and acceptance checks.
* The [brand pack](brand/README.md) includes artwork, terminal palettes and a standalone website demo.
* `.editorconfig`, `.gitattributes` and `.gitignore` set portable editor and Git defaults.
* `.github/hooks/`, `commitlint.config.cjs` and `cliff.toml` handle local checks and changelogs.
* `.github/` includes ownership, funding, issue, PR and release templates,
  repository policy CI and Dependabot updates for Actions.
* `AGENTS.md`, `CONTRIBUTING.md`, `SECURITY.md` and `CODE_OF_CONDUCT.md`
  describe how to work on the project and report concerns.

## Prerequisites

Contributors need Git with GPG signing, Bash, GitHub CLI, [Betterleaks](https://github.com/betterleaks/betterleaks),
Node.js and Commitlint. Maintainers also use git-cliff. See [tool installation](docs/setup.md#tools)
for versions and commands.

To [build and run the tests](docs/setup.md#native-tests), use Linux x86-64,
a C++20 compiler, CMake 3.20 or newer, Ninja, CTest and the zlib and OpenSSL development files.

## Contributor Checklist

* [ ] Review [CONTRIBUTING.md](CONTRIBUTING.md) and enable the repository hooks.
* [ ] Use synthetic test data. Keep original game files, world packs and saves out of Git.
* [ ] Run the [repository checks](docs/setup.md#repository-policy) before opening a pull request.

## Documentation

* [Development plan](docs/planning/execution-order.md)
* [Compatibility specification and world pack](docs/planning/compatibility.md)
* [Feasibility study and architecture](docs/planning/feasibility.md)
* [Repository setup and GitHub settings](docs/setup.md)
* [Issues, commits and pull requests](CONTRIBUTING.md)
* [Releases and back-merges](docs/releasing.md)
* [Security policy](SECURITY.md) and [Code of Conduct](CODE_OF_CONDUCT.md)

## Attribution

* [zlib](https://zlib.net/) for ZIP decompression and CRC-32
* [OpenSSL](https://openssl-library.org/) `libcrypto` for SHA-256 content identities
* [Commitlint](https://github.com/conventional-changelog/commitlint)
* [git-cliff](https://github.com/orhun/git-cliff)
* [Betterleaks](https://github.com/betterleaks/betterleaks)
