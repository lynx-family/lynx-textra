# iOS binary distribution

`LynxTextra` is distributed as a static XCFramework. Its versioned binary
Podspec can be explicitly published to the [Lynx Specs repository](https://github.com/lynx-family/Specs).
That repository is a publicly readable, self-hosted CocoaPods index; publishing
requires authorization. The binary ZIP remains a GitHub Release asset in
`lynx-family/lynx-textra`. Moving the index does not restrict binary downloads.

## Consume a released version

Add the Specs source and pin a version available in that repository:

```ruby
source 'https://github.com/lynx-family/Specs.git'
source 'https://cdn.cocoapods.org/'

platform :ios, '12.0'
use_frameworks! :linkage => :static

target 'YourApp' do
  pod 'LynxTextra', '1.0.1',
      :source => 'https://github.com/lynx-family/Specs.git'
end
```

`1.0.1` is an example: select an actually published version. Run `pod install
--repo-update` after updating the Podfile. Existing trunk versions remain in the
public CocoaPods index; explicitly selecting the Specs source avoids ambiguity
when both sources contain the same Pod name and version.

The package contains the native iOS/CoreText engine and its public C/C++ API.
Optional Skia/Skity host adapters do not introduce a bundled renderer dependency;
applications using those adapters must supply their renderer separately. The
source demos use `:path` to build the current checkout and do not exercise the
released binary package.

Binary releases require **iOS 12.0**, matching the Lynx XCFramework configuration.
This raises the binary package's previous iOS 10.0 declaration. Source-pod
configuration is separate. The release job uses `macos-15` and explicitly selects
its installed Xcode 16.4 (`DEVELOPER_DIR`) so a future default Xcode cannot silently
raise the binary's minimum OS. The archive build and generated binary Podspec use
the same `IOS_DEPLOYMENT_TARGET=12.0` value.

## Configure publishing

The **Build and Release SDK** workflow needs these repository or organization
settings made available to `lynx-textra`:

| Setting | Kind | Purpose |
| --- | --- | --- |
| `SPECS_REPO_APP_ID` | Actions variable | GitHub App used to publish Specs |
| `SPECS_REPO_APP_PRIVATE_KEY` | Actions secret | Corresponding GitHub App private key |

Install the App on the target Specs repository with **Contents: read and write**.
The workflow generates a short-lived installation token scoped to that repository.
The workflow publishes to `lynx-family/Specs` using the local repository name
`lynx-specs`. The standalone helper's `--repo-url` and `--repo-name` options are
available for separately configured environments; they do not change workflow
authorization or its target repository.
Its ordinary `GITHUB_TOKEN` uploads assets to this repository and does not provide
the cross-repository Specs write permission. No CocoaPods trunk token is needed.

## Release flow

Publishing a GitHub Release triggers the release workflow. Manual dispatch takes
an explicit existing release tag; the iOS path requires that release to have
already been published so CocoaPods can download its assets without workflow
credentials. Manual dispatch defaults to the iOS path; select all platforms only
when a combined release is intended. Select `android` to build Android alone.

Both release events and manual dispatch query the target GitHub Release's
`prerelease` flag. Prereleases upload only GitHub assets and skip Maven/Specs
publication, Specs credentials and the from-Specs consumer. Regular releases
publish to the selected platforms' registries. The archive integrity and
independent binary consumer checks run in both modes. Version suffixes do not
control this policy. See [SDK release policy](release.md).

Each build first restores the complete checksummed package when it exists.
On promotion, this skips SDK archiving. Separate publication jobs restore the
same package and never compile the SDK. See [release promotion](release.md).

For a new package, the workflow resolves and validates the tag, removes an optional leading `v` for
the Pod version, and checks out the tag's exact commit. It archives the device and
simulator frameworks, merges the XCFramework, and creates a binary Podspec from
`demos/darwin/ios/TextlayoutDemo/LynxTextra.podspec.erb`. That generated spec uses
the Release ZIP URL and SHA256. The root `LynxTextra.podspec` remains the source
build input, not the binary spec published to Specs.

After the assets are available, validation installs the HTTP archive in a new
consumer and builds it for iOS device arm64 and iOS Simulator arm64. When
the Release is not a prerelease, a separate Specs publisher uses `pod repo push --local-only` with full CocoaPods lint,
followed by an authenticated Git push. There is no separate preceding lint step.
It does not modify CocoaPods or disable lint.
The resulting index entry is `LynxTextra/<version>/LynxTextra.podspec.json`.

After publishing, a second independent consumer installs the exact version from
the Specs URL. Its Podfile uses only the fixed version and `:source`, with no
`:path` or `:podspec` override. A fresh `pod install --repo-update` must resolve
the requested index in `Podfile.lock`, and the installed Podspec must match the
generated release JSON in full before the device/simulator builds run. This
checks that the published index can actually deliver the intended binary.

Before uploading, the archive's SHA256, device/simulator arm64 slices, and
framework `MinimumOSVersion` values are checked against the Podspec. A binary
requiring a newer OS than the declared minimum is rejected. The independent
consumer repeats the minimum-OS check after installation. CI builds its consumer
at iOS 12.0, using the same Xcode as the release archive and full CocoaPods lint.

Versions and assets are immutable. Repeating an identical version may reuse the
matching remote entry; a different spec or binary at the same version fails.
Publish a new version to correct a released package. A retry after an upload or
Specs push failure should use the same tag and matching artifacts. The workflow
stores the ZIP, Ruby/JSON Podspecs and a source/checksum manifest together. Restore
checks the entire package against the current tag before reusing it. Legacy or
partial packages without a complete manifest fail rather than being rebuilt.
Uploads compare any existing assets and never replace them with a new build.

## Validate a binary prerelease before merging

Manually dispatch **Build and Release SDK** from the candidate branch with:

- `platform`: `ios`
- `validation`: `true`
- `tag`: a new reserved test version such as `0.0.1-alpha.207.20261202.1`

Validation accepts only `0.0.1-alpha.` followed by numeric dot-separated
components. A `0.0.0` prerelease is below CocoaPods' default external dependency
requirement of `>= 0`. The workflow creates a tag at the selected commit and a
non-latest prerelease, builds/uploads its binary and Podspec, and installs/links
an independent binary consumer. The repository's own `GITHUB_TOKEN` creates the
tag and prerelease; these token-generated events do not start another release
workflow.

This mode follows the prerelease policy: it does not create a Specs App token,
write to Specs, or run the from-Specs consumer. Specs credentials are not
required. It validates binary distribution, not end-to-end registry publication.
The test Release and its assets remain real GitHub records.

To validate registry publication, use an intended regular Release with configured
Specs credentials and check its final from-Specs consumer step. Marking a Release
as regular enables real package registry writes for every selected platform.

## Validate a binary locally

Install Ruby and the gems specified by the demo Gemfile first:

```sh
cd demos/darwin/ios/TextlayoutDemo
bundle install
cd ../../../..

python3 tools/ios_tools/verify_binary_pod.py \
  --spec out/ios-release/LynxTextra.podspec.json \
  --output-dir /tmp/textra-ios-binary-check
```

The output directory must be empty. The helper accepts either Ruby or JSON
Podspecs and uses the repository's demo Gemfile by default; `--gemfile` selects a
different compatible local bundle. The archive must have an HTTPS URL and SHA256.
HTTP on localhost is also accepted for local package validation before upload.

The helper creates a standalone Xcode project with a `:podspec` dependency,
downloads the declared archive, and compiles and links a small C/C++ consumer
using `<textra/...>` headers. It neither adds checkout header search paths nor
builds Textra sources. CocoaPods home, Specs repositories, and archive caches are
isolated under the output directory. Logs and `report.json` remain there.
The temporary consumer targets iOS 15.0 by default (`--deployment-target` can
override it); this does not change the SDK's deployment target.

After a version is published, verify the Specs index itself instead of passing a
local Podspec as the dependency:

```sh
python3 tools/ios_tools/verify_binary_pod.py \
  --specs-version 0.0.1-alpha.207.20261202.1 \
  --specs-url https://github.com/lynx-family/Specs.git \
  --expected-spec out/ios-release/LynxTextra.podspec.json \
  --deployment-target 12.0 \
  --output-dir /tmp/textra-ios-specs-check
```

`--expected-spec` is required in this mode and is used only for verification; it
is never supplied as a CocoaPods dependency override. The declared version,
HTTP archive/checksum, all other Podspec attributes, and resolved Specs source
must agree with the installed version. Both modes use isolated CocoaPods state.

To also run the full CocoaPods validator on a current Xcode installation:

```sh
export BUNDLE_GEMFILE="$PWD/demos/darwin/ios/TextlayoutDemo/Gemfile"
export XCODE_XCCONFIG_FILE="$(mktemp /tmp/textra-ios-validation.XXXXXX)"
printf '%s\n' 'IPHONEOS_DEPLOYMENT_TARGET = 15.0' > "$XCODE_XCCONFIG_FILE"
bundle exec pod spec lint out/ios-release/LynxTextra.podspec.json --allow-warnings
```

Keep this temporary setting for a subsequent `pod repo push` on the same Xcode
installation. Remove the environment variable after validation or publishing to
avoid affecting unrelated Xcode builds.

These checks establish archive integrity, binary installation, exported headers,
and device/simulator linking. They do not launch the app or establish rendering
correctness, including the Skity/CoreText host integration. Run the relevant
device or simulator demo separately when validating rendering changes.

To publish an already validated spec manually from a configured environment:

```sh
export BUNDLE_GEMFILE="$PWD/demos/darwin/ios/TextlayoutDemo/Gemfile"
# Supply SPECS_REPO_GITHUB_APP_TOKEN through the environment, never a URL.
python3 tools/ios_tools/publish_specs.py \
  --spec out/ios-release/LynxTextra.podspec.json
```

This last command writes to the Specs repository. Local validation commands above
do not publish anything.
