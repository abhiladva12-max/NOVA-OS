#!/usr/bin/env bash
# Delete generated files (only the build/ folder).
set -euo pipefail
cd "$(dirname "$0")"
make clean
