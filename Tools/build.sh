#!/usr/bin/env bash
# Builds the editor target from Git Bash. Override UE_ROOT if the engine lives elsewhere.
set -e
UE_ROOT="${UE_ROOT:-C:/Program Files/Epic Games/UE_5.8}"
PROJECT="$(cygpath -w "$(cd "$(dirname "$0")/.." && pwd)/UAVTrainer.uproject")"
"$UE_ROOT/Engine/Build/BatchFiles/Build.bat" "${1:-UAVTrainerEditor}" Win64 Development "-Project=$PROJECT" -WaitMutex "${@:2}"
