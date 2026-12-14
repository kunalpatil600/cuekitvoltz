#!/usr/bin/env bash
# Run a heavy job (render, TTS, Blender, neon) in its own memory-capped systemd unit, so an OOM kills only the job,
# never the VS Code / Claude Code session. Output goes to renders/_logs/<unit>.log.
#   scripts/capped.sh <name> [--mem 2900M] [--wait] -- <command ...>
#   scripts/capped.sh saathi-render --mem 3200M -- bash renders/_tmp/saathi-v2-final.sh
# Without --wait it returns at once and prints the unit + log path; watch with `tail -f <log>` or
# `systemctl --user is-active <unit>`. Units use --collect, so a failed one never blocks the name.
set -euo pipefail
[ $# -ge 3 ] || { sed -n '2,8p' "$0"; exit 2; }
name=$1; shift; mem=2900M; wait=0
while [ $# -gt 0 ] && [ "$1" != "--" ]; do
  case $1 in --mem) mem=$2; shift 2;; --wait) wait=1; shift;; *) echo "unknown option $1" >&2; exit 2;; esac
done
[ "${1:-}" = "--" ] && shift
[ $# -gt 0 ] || { echo "no command after --" >&2; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
unit="cue-${name}-$(date +%H%M%S)"
log="$root/renders/_logs/$unit.log"; mkdir -p "$root/renders/_logs"
bat=$(cat /sys/class/power_supply/BAT*/status 2>/dev/null | head -1 || true)
[ "$bat" = "Discharging" ] && echo "WARNING: on battery (Discharging) - GPU is ~5x slower; run previews only." >&2
cmd=$(printf '%q ' "$@")
args=(--user --unit="$unit" --collect -p MemoryMax="$mem" -p MemorySwapMax=0 -p OOMScoreAdjust=900
      --working-directory="$root" -E PATH="$PATH" -E HOME="$HOME" -E TMPDIR="$root/renders/_tmp")
[ $wait = 1 ] && args+=(--wait --quiet)
mkdir -p "$root/renders/_tmp"
systemd-run "${args[@]}" bash -c "$cmd > '$log' 2>&1"
echo "unit: $unit  log: $log"
