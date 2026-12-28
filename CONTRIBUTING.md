# Working on this repository

**Everything here is written in English, always:** the README and its version notes, the texts in `spappstore.json`, commit messages, pull requests and releases. Notes drafted in another language are translated before they are published.

Before publishing a version, check that its entry in `README.md` is in English.

The app itself is developed in [KristupasTrr/SensusCarPlay-Source](https://github.com/KristupasTrr/SensusCarPlay-Source).

## Releases

When a pull request with a new version is merged, the workflow [release.yml](.github/workflows/release.yml) creates the GitHub release `aster-v<version>` with the package. The version comes from `spappstore.json`, the notes from the section `## <version> • <title>` in `README.md`. A version that has a release is left alone.
