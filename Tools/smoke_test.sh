#!/usr/bin/env bash
# Plays the mission on one map end to end with the scripted demo, off screen. Screenshots land in Saved/Demo.
# Usage: Tools/smoke_test.sh [map seed]
set -e
UE_ROOT="${UE_ROOT:-C:/Program Files/Epic Games/UE_5.8}"
ROOT="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
rm -rf "$ROOT/Saved/Demo"
"$UE_ROOT/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$ROOT/UAVTrainer.uproject" -game -RenderOffScreen \
  -ResX=1920 -ResY=1080 -ForceRes -nosound -unattended -nosplash -UAVDemo -UAVDemoSeed="${1:-1}" -log=smoke.log >/dev/null 2>&1 || true
grep -E "UAVDEMO" "$ROOT/Saved/Logs/smoke.log"
grep -q "UAVDEMO RESULT" "$ROOT/Saved/Logs/smoke.log"
