#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

PREM="vendor/Binaries/Premake/premake5"
CC_NAME="${CC_NAME:-clang}"

if ! command -v "$CC_NAME" >/dev/null 2>&1; then
    echo "Compiler '$CC_NAME' not found. Install clang or set CC_NAME=gcc." >&2
    exit 1
fi

if [ ! -f "$PREM" ]; then
    echo "Premake binary not found at $PREM" >&2
    exit 1
fi

chmod +x "$PREM"
"$PREM" --cc="$CC_NAME" --file=Build.lua gmake
