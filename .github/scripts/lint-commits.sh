#!/usr/bin/env bash
set -euo pipefail

# Commitlint 21 can silently ignore --git-log-args=--no-merges. Let Git select
# the incoming commits and lint each full message, including body and trailers.
git rev-list --no-merges "${1:?missing base}..${2:?missing head}" |
  while IFS= read -r sha; do
    printf 'Linting %s\n' "$sha"
    git show --no-patch --format=%B "$sha" | commitlint
  done
