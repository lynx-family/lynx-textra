#!/usr/bin/env bash
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
set -euo pipefail

sdk_root="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
if [[ -z "$sdk_root" ]]; then
  adb_path="$(command -v adb)"
  sdk_root="$(dirname "$(dirname "$(readlink -f "$adb_path")")")"
fi
test -d "$sdk_root/platform-tools"
echo "ANDROID_HOME=$sdk_root" >> "$GITHUB_ENV"
echo "ANDROID_SDK_ROOT=$sdk_root" >> "$GITHUB_ENV"
echo "$sdk_root/platform-tools" >> "$GITHUB_PATH"
if [[ "${1:-}" == --install ]]; then
  sdkmanager --sdk_root="$sdk_root" --install "cmake;3.18.1" "platform-tools" \
    "platforms;android-29" "build-tools;30.0.2" "platforms;android-35" \
    "build-tools;35.0.0" "ndk;21.1.6352462"
fi
