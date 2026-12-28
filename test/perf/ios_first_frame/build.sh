#!/bin/bash
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
set -euo pipefail

# Run from the engine checkout. Use this same source for both binaries.
source_dir=$(cd "$(dirname "$0")" && pwd)
out=out/ios-first-frame
export PATH="$PWD/buildtools/gn:$PWD/buildtools/ninja:$PATH"
gn gen "$out" --args='target_os="ios" target_cpu="arm64" is_debug=false
  use_flutter_cxx=false enable_lto=true symbol_level=0 use_xcode=true
  use_ios_simulator=true target_environment="simulator" ios_deployment_target="15.0"'
ninja -C "$out" capi
objects=()
while IFS= read -r object; do
  objects+=("$out/$object")
done < <(ninja -C "$out" -t inputs capi | grep '\.o$')
xcrun --sdk iphonesimulator clang++ -target arm64-apple-ios15.0-simulator \
  -O2 -std=c++17 -fobjc-arc -Ipublic "$source_dir/main.mm" "${objects[@]}" \
  -framework UIKit -framework Foundation -framework CoreGraphics \
  -framework CoreText -licucore -Wl,-dead_strip -o "${1:?output path required}"
