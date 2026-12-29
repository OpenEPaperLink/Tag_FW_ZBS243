# Releases

## Versions

`FW_VERSION` in `firmware/net.h` (2 bytes, written as 4 hex digits, for example `001E`). The image carries it in its
marker `OEPL2-FW/<build>/<version>`, which the coordinator reads.

## Making a release

1. Bump `FW_VERSION` in `firmware/net.h`.
2. Add a section for it to [CHANGELOG.md](../CHANGELOG.md): `## 001F`, then what changed.
3. Commit, then tag and push: `git tag v001F && git push origin v001F`.

The [build workflow](../.github/workflows/build.yml) builds every board, checks that the tag matches `net.h`, and
publishes a release with the files below and the changelog section as its notes.

## Release files

| file | what |
|---|---|
| `oepl2-zbs243-<build>-<version>.bin` | the firmware for one board, for over-the-air updates and for a programmer |
| `manifest.json` | the release manifest ([OEPL2_Protocol spec/10](https://github.com/OpenEPaperLink/OEPL2_Protocol/blob/main/spec/10-firmware-update.md#release-manifest)), with `requires` when a release needs newer APs or a newer coordinator |

The coordinator has this repository among its default firmware sources: it downloads the files for the boards in a
network and offers the update on each tag.
