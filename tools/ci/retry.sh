#!/usr/bin/env bash
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.

set -u

if [[ $# -lt 2 || ! "$1" =~ ^[1-9][0-9]*$ ]]; then
  echo "Usage: $0 <attempts> <command> [args ...]" >&2
  exit 2
fi

attempts="$1"
shift
for ((attempt = 1; attempt <= attempts; attempt++)); do
  if "$@"; then
    exit 0
  else
    status=$?
  fi
  if ((attempt < attempts)); then
    echo "Attempt $attempt of $attempts failed (exit $status). Retrying." >&2
    sleep "$((5 * attempt))"
  fi
done
exit "$status"
