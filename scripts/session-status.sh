#!/usr/bin/env bash
# SessionStart hook: one-line machine status for Claude (power, RAM, GPU, leftovers, running jobs). Takes ~2 s (nvidia-smi wakes the GPU).
bat=$(cat /sys/class/power_supply/BAT*/status 2>/dev/null | head -1); bat=${bat:-unknown}
ram=$(free -m 2>/dev/null | awk '/^Mem:/{print $7" MB free of "$2" MB"}')
gpu=$(timeout 2 nvidia-smi --query-gpu=name,memory.used,memory.total --format=csv,noheader 2>/dev/null | head -1)
tmp=$(ls -d /tmp/remotion-* 2>/dev/null | wc -l)
jobs=$(systemctl --user list-units 'cue-*' --state=active --no-legend --plain 2>/dev/null | awk '{print $1}' | tr '\n' ' ')
echo "Machine: power=$bat | RAM ${ram:-?} | GPU ${gpu:-none} | /tmp/remotion leftovers=$tmp | running cue jobs: ${jobs:-none}"
[ "$bat" = "Discharging" ] && echo "On battery: previews and short jobs only (see CLAUDE.md Machine)."
[ "$tmp" -gt 0 ] && echo "Clear the leftover /tmp/remotion-* dirs before a render (they use RAM)."
exit 0
