# SDK release policy

GitHub Release's **Set as a pre-release** flag determines registry publication.
Manual dispatch defaults to `release_channel=prerelease` and checks that the target Release matches. Select `stable` for a regular release.
Version suffixes such as `alpha` and `rc` do not determine this policy.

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
| Android | `lynxtextra-<tag>.aar`, `lynxtextra-maven-<tag>.zip` | Maven Central |
| iOS | `LynxTextra-<tag>.xcframework.zip`, `LynxTextra.podspec`, `LynxTextra.podspec.json` | `lynx-family/Specs` |
| Harmony | `lynxtextra-harmony-<version>.har`, versioned changelog | OHPM |

Each platform also uploads `textra-<platform>-<tag>.manifest.json`, containing its
repository, tag, exact source commit, file sizes and SHA256 hashes. The manifest
is uploaded last as the package completion marker. Uploads never replace assets:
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
- iOS publishes a versioned Podspec to Lynx Specs using the same checked
  XCFramework URL and SHA-256.
- Harmony builds a HAR with the Snapshot version in its package metadata and
  stores it with a separate `harmony-snapshot` manifest before OHPM uploads it.

The GitHub packages for the unsuffixed tag are also prepared for promotion.
Android's signed Portal ZIP is generated locally, and its AAR must exactly match
the standalone GitHub AAR. Harmony packages both versions at build time so
promotion can reuse the correct HAR without rewriting compiled metadata.

SDK sources are checked out at the resolved tag commit. Tooling is preserved
from the workflow commit before that checkout, so manual runs do not silently
switch to older publication helpers from the SDK tag.

Daily uses the same AAR, XCFramework and HAR build entry point. Its packages
are stored as GitHub assets for benchmarking.

## Promote a prerelease

1. Wait for all prerelease package builds to succeed.
2. Edit the same GitHub Release and clear **Set as a pre-release**.
3. Its `released` event runs the workflows. Existing complete packages are
   restored and SDK compilation is skipped, then registry publication proceeds.

The workflows subscribe to `published` for prereleases and `released` for regular
releases and promotions. A job filter skips the companion `published` event for
regular releases to avoid double publication. Per-tag concurrency serializes
runs. Regular releases created directly also build packages on their first run.

If needed, retry from Actions using an existing Release tag:

```sh
# Android and iOS: strictly reuse existing packages.
gh workflow run release.yml --ref main \
  -f tag=1.2.3 -f platform=all -f release_channel=stable -f publish_only=true

# Harmony: strictly reuse its existing package.
gh workflow run harmony_release.yaml --ref main \
  -f tag=1.2.3 -f release_channel=stable -f publish_only=true
```

`release.yml` accepts `ios` (default), `android`, and `all` (Android and iOS).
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
Do not change it while publishing jobs are running. Converting back to prerelease
does not remove versions already published to registries. A failed partial asset
upload must be repaired using the original package/manifest; a normal retry will
not overwrite it with a new build.

Clearing the flag switches registry publication to the unsuffixed tag version. Promoting
`1.2.3-rc.1` still publishes version `1.2.3-rc.1`. To publish version `1.2.3`,
create/build that tag first; it can itself be marked as a prerelease for testing.

## Compatibility and validation

This package-manifest format applies to releases built with these workflows.
Older releases without a complete manifest cannot be promoted through the new
path: use a new tag, or explicitly audit and restore the original files and
matching manifest. Never rebuild and overwrite an existing release.

`validation=true` with `platform=ios` creates an isolated non-latest prerelease
and validates/stores its GitHub binary package without writing to Specs. It
cannot be combined with `publish_only=true`. See
[iOS binary distribution](ios-release.md) for details.

Merge the workflow changes before creating tags that should support automatic
promotion. Existing tags/runs keep their original workflow definitions. Manual
runs from an updated branch use that workflow version and the requested SDK tag.
