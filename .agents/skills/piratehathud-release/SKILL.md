---
name: piratehathud-release
description: Prepare a PirateHatHUD version on main and create or resume a GitHub draft release through the Prepare release workflow. Use for release preparation, tagging, and verification of the CI-built ZIP.
---

# Prepare a PirateHatHUD draft release

Finish with a verified GitHub release whose `isDraft` value is `true`. Work directly on `main` in `Kryptesa/PirateHatHUD`. Run the commands below from the repository root and check each exit status before the next step. Follow the [release procedure](../../../docs/releases.md) and [release commit convention](../../../AGENTS.md#release-commits).

## Identify the candidate

On a retry, recover the original version, release commit, and run URL from the current task before calculating a version. For a new release, use the requested mod version. If none was specified, check for an existing candidate or draft first. For a patch-only change, use the next patch after the latest published release and state that choice. Clarify the intended version if several candidates or a larger version bump are plausible. Set `$version` to the chosen number, `$tag = "v$version"`, and `$repo = 'Kryptesa/PirateHatHUD'`.

Check the current branch, origin, working tree, and authenticated GitHub access. Fetch `origin/main` and tags. Fast-forward a behind checkout and account for local changes and outgoing commits before pushing.

Check local and remote tags, GitHub releases (including drafts), and any previous workflow run for this candidate. An authenticated "not found" means the release is absent. Resolve access or network errors before treating it as absent.

- **Existing draft:** verify its tag, the successful workflow run, and its asset using the steps below. Reuse a matching draft.
- **Already public:** report the existing release URL and finish.
- **Existing commit, tag, or in-flight run:** resume at the first missing step after checking its identity. An existing tag must be annotated, point to the intended release commit on `main`, and match its remote counterpart if one exists. If it points elsewhere, report the conflict and preserve it.

## Prepare main

1. Compare the candidate with the last published tag. Summarize the changes players will see. Use actual test results and distinguish an in-game check of the fix from testing the final archive. Write the release materials in English.
2. Set the version in `CMakeLists.txt`, update the current version and ZIP references in `README.md`, add the dated section to `CHANGELOG.md`, and write `release_notes.md` headed `# Pirate Hat HUD X.Y.Z`. Keep earlier release history intact.

   For every new release, including hotfixes, use the matching `CHANGELOG.md` section to prepare [nexus_changelog.txt](../../../nexus_changelog.txt). Include this file in the release commit.

   - Put the bare version number (`X.Y.Z`) on the first line. Prepend the new block or update it in place on a retry. Keep older entries intact, newest first, with one blank line between versions.
   - Write short English changes for players, one complete change per line. Nexus renders each line as a list item. Omit bullet markers, Markdown, BBCode, manual line breaks within a change and blank lines within a version.
   - Keep relevant game versions and controls. Skip internal implementation details, test reports, installation steps and references to other mods. Review the summary against the source changelog before staging.
3. Run the formatting check, the Release build with architecture-check and CTest, and the research-tool tests. The [Prepare release workflow](../../../.github/workflows/prepare-release.yml) specifies the commands and dependencies. Record the results and any outstanding gameplay checks.
4. Validate the candidate with `python tools/release/check_release.py --tag $tag --subject "Release $version"` and `git diff --check`. Stage the release files, review the staged diff, and commit with subject `Release X.Y.Z` and the required `Changes:`, `Validation:`, and `Compatibility:` paragraphs. Run the metadata validator again using the actual commit subject.
5. Create the annotated tag on that commit. For a fresh release, push the branch and that specific tag together.

   ```powershell
   git tag -a $tag -m "Release $version" HEAD
   git push --atomic origin refs/heads/main "refs/tags/$tag"
   ```

   On a resumed release, reuse completed steps. Compare the remote tag's peeled commit (`git ls-remote origin "refs/tags/$tag^{}"`) with the release commit and confirm that `origin/main` contains it.

## Build the draft with GitHub Actions

Dispatch once from `main` with the exact tag.

```powershell
gh workflow run prepare-release.yml --repo $repo --ref main -f "tag=$tag"
```

Save the returned run URL and numeric `$runId` when available. If the CLI gives no URL or the connection drops, use `gh run list --workflow prepare-release.yml --branch main --event workflow_dispatch --repo $repo` to find candidate runs around the dispatch time. Wait for the checkout logs if necessary. Confirm the checkout step used `refs/tags/$tag` and the expected commit in `gh run view $runId --repo $repo --log`. The branch, start time, or most recent run alone cannot identify the input tag. If attribution is still uncertain, report the candidate run URLs and preserve their state.

Watch the identified run through completion with `gh run watch $runId --repo $repo --exit-status`. If it finished during recovery, inspect its conclusion directly.

For failure, inspect `gh run view $runId --repo $repo --log-failed` and the draft state. Retry a transient failure once its cause is understood and the workflow can complete. The workflow refuses to overwrite an existing release. If a partial draft blocks recovery, report its URL, the missing or mismatched asset, and the failed step. Get explicit approval before removing a draft. A source change after tagging needs a new release version.

## Verify the workflow asset and stop at draft

Run the verifier from the repository root with the release tag and the Actions run ID.

```powershell
python .agents/skills/piratehathud-release/scripts/verify_draft.py $tag $runId
```

The verifier checks the successful workflow's log for the tag, packaged commit, and ZIP digest. It compares the draft notes with the tagged file, downloads the attachment into a temporary directory, verifies its SHA-256 against both Actions and GitHub Releases, checks the package contents, and reads the draft state again. For a historical run that predates digest logging, report which evidence is available and that the archive's build-time hash was not recorded.

Report the draft URL, Actions run URL, tag and commit, ZIP name and SHA-256, and any outstanding in-game checks. Link to the current Nexus entry in `nexus_changelog.txt` for copying without the version header. Leave the verified release in draft for review.
