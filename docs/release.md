# SDK release policy

GitHub Release's **Set as a pre-release** flag determines registry publication.
Manual dispatch defaults to `release_channel=prerelease` and checks that the target Release matches. Select `stable` for a regular release.
Regular releases require an `a.b.c` version with three numeric components and
no suffix. Tags such as `1.2.3` and `v1.2.3` both publish version `1.2.3`.
Use the prerelease channel for versions with suffixes such as `alpha` or `rc`.

| Release state | Build/store GitHub packages | Publish to package registries |
| --- | --- | --- |
| Published prerelease | Yes, or reuse verified packages | Sonatype Snapshots, Lynx Specs and OHPM with `-SNAPSHOT` |
| Published regular release | Yes, or reuse verified packages | Maven Central, Lynx Specs and OHPM with the tag version |
| Daily prerelease or isolated iOS validation | GitHub assets only | No |
| Draft, missing release, unavailable or malformed status | Stop | No |

## Build once, publish the same packages

Build jobs store complete packages in GitHub Release assets. Separate publication
jobs download and verify those packages; they contain no SDK compilation steps.

| Platform | GitHub assets | Registry |
| --- | --- | --- |
| Android | `lynxtextra-<tag>.aar`, plus a signed Maven ZIP for regular releases | Sonatype Snapshots or Maven Central |
| iOS | `LynxTextra-<tag>.xcframework.zip` and both Podspec formats with the channel's version | `lynx-family/Specs` |
| macOS | `lynxtextra-macos-<tag>.tar.gz` with a universal dylib, public headers, license and `sdk.json` | GitHub Release only |
| Harmony | One HAR with the channel's version, plus a changelog asset for regular releases | OHPM |

Each platform also uploads `textra-<platform>-<tag>.manifest.json`, containing its
repository, tag, exact source commit, file sizes and SHA256 hashes. The manifest
is uploaded last as the package completion marker. Prereleases use
`android-snapshot`, `ios-snapshot`, `harmony-snapshot`, and `macos-snapshot` in the manifest name. Uploads never replace assets:
existing files must have identical bytes. Restore verifies the manifest, current
tag commit and all files in an isolated directory before making them available
to a publisher. An optional leading `v` is retained in the tag and removed from
the package version.

For a tag such as `v0.3.0-rc.9`, prereleases publish version
`0.3.0-rc.9-SNAPSHOT` to all three registries:

- Android publishes the verified GitHub AAR with Gradle to Sonatype Snapshots.
  Enable snapshots for the Central namespace and configure the
  `MAVEN_CENTRAL_TOKEN_USERNAME` and `MAVEN_CENTRAL_TOKEN_PASSWORD` secrets.
  Consumers must add the Sonatype Snapshot repository.
- iOS generates the Snapshot Podspec during packaging and publishes the
  verified JSON from the GitHub assets to Lynx Specs.
- Harmony builds a HAR with the Snapshot version in its package metadata and
  stores it with a separate `harmony-snapshot` manifest before OHPM uploads it.

For regular releases, the AAR inside the signed Maven Portal ZIP must exactly
match the standalone GitHub AAR.

SDK sources are checked out at the resolved tag commit. Tooling is preserved
from the workflow commit before that checkout, so manual runs do not silently
switch to older publication helpers from the SDK tag.

## Shared packaging tools

| Tool | Used by | Responsibility |
| --- | --- | --- |
| `tools/ios_tools/build_release_sdk.py` | Regular Release, prerelease, Daily | Build the Android AAR, iOS XCFramework and Harmony HAR from a prepared checkout |
| `tools/ios_tools/package_release_sdk.py` | Regular Release, prerelease, Daily | Build the macOS arm64/x86_64 universal dylib and assemble the SDK archive. Also wraps mobile SDKs in archives for Daily |
| `tools/ios_tools/release_utils.py` | Regular Release, prerelease, Daily | Share GitHub asset access and checksums. Regular Release and prerelease also use it to validate the tag and channel |
| `tools/ios_tools/release_assets.py` | Regular Release, prerelease | Verify and restore per-platform packages for a tag, including macOS |
| `tools/daily_release.py` | Daily | Track current and previous Daily builds and verify SDK and performance-host archives |

Ordinary release events include macOS. Both release channels upload the macOS
archive only to GitHub. The archive records the tag version for regular releases
and the Snapshot version for prereleases. Daily uses the same archive format
and additionally stores the linked performance hosts for comparison.

## Start a regular release

Create a new tag and publish it as a regular GitHub Release. The workflow builds
that tag's packages using its version, without appending the Snapshot suffix.
Use the original channel to retry publication for an existing tag.

The workflows subscribe to `published` for prereleases and `released` for regular
releases. A job filter skips the companion `published` event for regular releases
to avoid double publication. Per-tag concurrency serializes runs.

If needed, retry from Actions using an existing Release tag:

```sh
# Android, iOS, and macOS: strictly reuse existing packages.
gh workflow run release.yml --ref main \
  -f tag=1.2.3 -f platform=all -f release_channel=stable -f publish_only=true

# Harmony: strictly reuse its existing package.
gh workflow run harmony_release.yaml --ref main \
  -f tag=1.2.3 -f release_channel=stable -f publish_only=true
```

`release.yml` accepts `ios` (default), `android`, `macos`, and `all` (Android, iOS, and macOS).
Harmony has its own workflow. `publish_only=true` fails if the verified package
is absent; it never falls back to compilation. Normal runs build only when no
package or partial package exists for that platform. A missing manifest, missing
file, moved tag, incorrect Maven version, missing signature files, or mismatched checksum
stops the workflow instead of rebuilding a previously uploaded package.

iOS publication still compiles independent consumer apps and runs CocoaPods
validation. These checks compile/link the consumer, not the SDK. Maven and OHPM
retain their existing registry behavior for retries after a successful upload;
this change does not add deduplication inside those registries. iOS retains its
existing matching-Specs-entry checks.

The Release flag is resolved at the start and checked again before publication.
Keep the Release flag fixed for the life of the tag. A failed partial asset upload
must be repaired using the original package and manifest. Uploads use immutable
filenames, so a retry preserves any files that were already published.

## Compatibility and validation

This package-manifest format applies to releases built with these workflows.
A retry requires a manifest that matches the tag, channel, and assets.

`validation=true` with `platform=ios` creates an isolated non-latest prerelease
and validates/stores its GitHub binary package without writing to Specs. It
cannot be combined with `publish_only=true`. See
[iOS binary distribution](ios-release.md) for details.

Existing workflow runs keep their original definitions. Manual dispatch uses the
workflow at the dispatch ref and the SDK source at the requested tag.
