# Working in this repository

- Read [CONTRIBUTING.md](CONTRIBUTING.md) and the affected code before editing.
  Preserve unrelated work. Ask before changing scope, permissions or dependencies.
- Start from current `origin/develop` on `<type>/<user>-<six-hex-id>-<description>`.
  Never push directly to `main` or `develop`.
- For behavior changes, reproduce the problem with a focused test, make it pass,
  then refactor. Run the relevant checks and review the diff before handoff.
- Use the original game files in `local/` as read-only inputs for local research,
  import and verification. Never stage, commit or upload those files, excerpts,
  extracted assets or converted packs to GitHub. This includes issues, PRs,
  logs, artifacts and releases. Only publish format facts such as field offsets
  and aggregate counts. Use synthetic data in shared tests and examples.
- Do not read or commit credentials. Use examples with placeholders. Keep the
  staged Betterleaks and commit-message hooks enabled; never bypass a failed check.
- Sign Conventional Commits with GPG. Explain what changed and why. Stage only
  intended files and report the tests run, failures and outstanding risks.
- Use the [PR template](.github/PULL_REQUEST_TEMPLATE.md). Complete the Test Plan
  against the current head before approval. `kyau` signs and reviews;
  `kyaulabs-bot` opens and merges PRs after the required checks pass.
- Automatically [release](docs/releasing.md) each verified milestone using SemVer.
  Mark every `v0.Y.Z` as a GitHub pre-release, never Latest. Reserve `v1.0.0`
  for the completed project. Promote through `develop` and `release/X.Y.Z` to
  `main`, publish source and checksums from the signed tag, then back-merge to
  `develop`. Never bypass protections or publish work in progress.
