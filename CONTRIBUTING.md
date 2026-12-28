# Working on this repository

**Everything here is written in English, always:** the README and its version notes, the texts in `spappstore.json`, commit messages, pull requests and releases. Notes drafted in another language are translated before they are published.

Before publishing a version, check that its entry in `README.md` is in English.

The app itself is developed in [KristupasTrr/SensusCarPlay-Source](https://github.com/KristupasTrr/SensusCarPlay-Source).

## Releases

When a pull request with a new version is merged, the workflow [release.yml](.github/workflows/release.yml) creates the GitHub release `v<version>` with the package. The version comes from `spappstore.json`, the notes from the section `## <version> • <title>` in `README.md`. A version that has a release is left alone.

## Syncing with upstream

Keep `origin` pointed at your fork. Run `./sync-upstream.sh` to configure the original
project as `upstream`, fetch its main branch and list incoming commits. This leaves
your working files alone. To integrate the changes, start from your latest Aster branch.

```sh
git switch -c sync/upstream-update
./sync-upstream.sh --merge
git status
```

The merge stops before committing. Review conflicts and staged changes with
`git diff --cached`. Use `git merge --abort` to cancel an active merge.

Sync and build `SensusCarPlay-Source` first. Use the store merge for packaging
and workflow changes. Keep `source/` aligned with that tested source revision.
Keep the Aster entry in `spappstore.json` and only list Aster packages under
`0x000000D7`. Upstream ZIPs belong to `0x000000E9`. Before committing a release,
check the ZIP hash and version notes with `python3 .github/release_notes.py /tmp/aster-notes.md`.
