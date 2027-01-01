# Releasing NextMUD

Release each verified milestone automatically, starting with `v0.1.0` for the
compatibility baseline and brand pack. The maintainer agent runs this process
with the configured Git and GitHub identities. CI validates each head; it never
needs the maintainer's signing key. Stop on failed checks or missing permissions.

Merge finished work into `develop`, promote a reviewed `release/X.Y.Z` branch
to `main`, publish from that merge and back-merge `main` into `develop`.
Never publish an intermediate commit just because it reached `develop`.

## Choose the version

Inspect the commits and behavior since the last published `vX.Y.Z` tag. Follow
[Semantic Versioning](https://semver.org/): use the highest applicable change.

* **Major:** incompatible public changes (`!` or `BREAKING CHANGE:`).
* **Minor:** backwards-compatible functionality (`feat`).
* **Patch:** backwards-compatible fixes, including `fix` and `patch`.

During `0.x`, bump the minor version for new functionality or incompatible
changes and reset the patch number. Use a patch for compatible fixes and
maintenance-only milestones. Document migration steps for incompatible changes.
Keep the signed `v0.Y.Z` tags and mark every `0.x` milestone as a **GitHub
pre-release**, never Latest. Reserve `v1.0.0` for the completed project and its
stable public contract. No intermediate milestone or breaking change triggers
`1.0.0` automatically. Assess reverts and performance changes by their effect,
not their commit prefix.

## Prepare

Start with a clean checkout and a reviewed `origin/develop`. Confirm there is
no existing release branch, tag or GitHub release for the proposed version.
Use the actual version in place of `0.1.0`:

```sh
version=0.1.0
git fetch origin --tags
git switch -c "release/$version" origin/develop
git cliff --tag "v$version" --output CHANGELOG.md
```

`--tag` labels the upcoming entry without creating a Git tag. Use
`--github-repo kyaulabs/nextmud` if git-cliff cannot detect the upstream.
If git-cliff cannot open a SHA-256 repository, supply its `--from-context`
input from `git log --no-merges` with the original commit IDs, timestamps and
Conventional Commit groups from `cliff.toml`. Do not rewrite the repository.
Check links, previous releases, breaking changes and migration instructions.
Update project version files and stage them explicitly with the changelog.

```sh
git add CHANGELOG.md
git diff --cached
git commit -S -s -m "chore(release): prepare v$version" \
  -m "Record the reviewed changes and version for the release from develop."
git push -u origin HEAD
```

## Review and publish

1. `kyaulabs-bot` opens a [templated PR](../.github/PULL_REQUEST_TEMPLATE.md)
   from the release branch to `main`. Include the compatibility decision and
   validation evidence. Run all Test Plan items against the latest head.
   Check the proposed merge subject and body with `commitlint` before merging;
   keep each line within 100 characters.
2. Wait for required checks. After `kyau` approves, the bot merges the exact
   reviewed head with a merge commit. Do not squash, retag or publish the
   unmerged branch.
3. Verify the merged PR's commit SHA and the checks for that exact `main`
   commit. Check for an existing tag, draft or release before publishing.
4. Fill the [release template](../.github/RELEASE_TEMPLATE.md) outside the checkout.
   Use the version without `v` for `{{VERSION}}`, the exact `main` workflow URL
   for `{{CHECKS}}` and the comparison or first release commit for `{{CHANGES_URL}}`.
   Include only this milestone's changes, limitations and actual validation.
   Reject unresolved placeholders.

Use the merged PR number below. Verify the PR merged into `main`, check its
exact commit and review the tracked paths before tagging. Set `out` to a fresh
private temporary directory containing the rendered `release-notes.md`. Build
from the tag, never from the working directory. Publish only source and checksums.

```sh
pr=123
sha=$(gh pr view "$pr" --json mergeCommit --jq '.mergeCommit.oid')
git fetch origin main
test "$sha" = "$(git rev-parse origin/main)"
git tag -s "v$version" "$sha" -m "Release v$version"
git verify-tag "v$version"
git push origin "refs/tags/v$version"
archive="nextmud-$version.tar.gz"
git archive --format=tar.gz --prefix="nextmud-$version/" -o "$out/$archive" "v$version"
(cd "$out" && sha256sum "$archive" > SHA256SUMS && sha256sum --check SHA256SUMS)
gh release create "v$version" --verify-tag --draft --prerelease --title "NextMUD v$version" \
  --notes-file "$out/release-notes.md" "$out/$archive" "$out/SHA256SUMS"
```

Download the draft assets to a new directory. Check the filenames, archive
contents and checksum against the local build. Publish a verified `0.x` draft with:

```sh
gh release edit "v$version" --draft=false --prerelease --latest=false
gh release list --json tagName,isDraft,isPrerelease,isLatest
```

Check that the tag is published, marked as a pre-release and not Latest. Only
for the finished `v1.0.0` and subsequent stable releases, publish with
`--draft=false --prerelease=false --latest`. Verify the tag, notes, links and
checksums. On failure, verify the existing tag and resume at the missing step.
Never move a published tag.

## Back-merge

Have `kyaulabs-bot` open a PR from `main` to `develop`. Run the checks and Test
Plan again, obtain `kyau`'s approval and merge with a merge commit. Verify
`git merge-base --is-ancestor "$sha" origin/develop` after fetching. Check that
referenced issues closed on the default branch. Retain `release/X.Y.Z`.
