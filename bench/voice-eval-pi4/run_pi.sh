#!/usr/bin/env bash
# Run every measurement of README.md on a Raspberry Pi and keep the logs in results/<hostname>-<date>/.
#
#   ./run_pi.sh                 all runs, then a 10-minute sustained run with temperature/clock/throttle/CPU sampling
#   SUSTAIN=1800 ./run_pi.sh    longer sustained run
#   PAR=4 ./run_pi.sh           sustained run with four copies at once (all four cores busy)
#   MODELS=/path/to/models      where oido_v2b.tnm, oido_v2a.tnm, oido_v2.tlm, tvoca.bin, phonemizer*.bin are
#
# Builds first if build/pi_voice_bench is missing (needs gcc, g++, python3 and ../voice-eval/third_party).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
M="${MODELS:-$here/../voice-eval/models}"
B="$here/build/pi_voice_bench"
[ -x "$B" ] || "$here/build.sh"
out="$here/results/$(hostname)-$(date +%Y%m%d-%H%M)"
mkdir -p "$out"
sustain="${SUSTAIN:-600}"
base=(--tts "$M/tvoca.bin" --lm "$M/oido_v2.tlm")

{
  echo "date: $(date -Is)"
  echo "model: $(tr -d '\0' </proc/device-tree/model 2>/dev/null || echo unknown)"
  echo "kernel: $(uname -srm)"
  grep -m1 -E 'Revision' /proc/cpuinfo || true
  free -m | sed -n 1,2p
  echo "governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null)"
  echo "max freq kHz: $(cat /sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq 2>/dev/null)"
  command -v vcgencmd >/dev/null && { vcgencmd version | head -1; vcgencmd measure_temp; vcgencmd get_throttled; vcgencmd get_config arm_freq; }
  uptime
} | tee "$out/platform.txt"

run() {  # name args...
  local name=$1; shift
  echo "### $name" | tee -a "$out/summary.txt"
  local timer=(); [ -x /usr/bin/time ] && /usr/bin/time -v true >/dev/null 2>&1 && timer=(/usr/bin/time -v)  # GNU time: apt install time
  "${timer[@]}" "$B" "$@" >"$out/$name.log" 2>"$out/$name.time" || { echo "FAILED (see $out/$name.time)"; return; }
  grep -E 'LOAD|FIRST_AUDIO|SELFTEST|MEM' "$out/$name.log" | tee -a "$out/summary.txt"
  grep -E 'Maximum resident' "$out/$name.time" | tee -a "$out/summary.txt" || true
}

# the ESP32 configuration first, then the Pi-only options
run v2b_b2       "${base[@]}" --asr "$M/oido_v2b.tnm" --phon "$M/phonemizer_trim.bin" --beam 2 --topk 3 --wav "$out"
run v2b_b4       "${base[@]}" --asr "$M/oido_v2b.tnm" --phon "$M/phonemizer_trim.bin" --beam 4 --topk 6
run v2b_b8       "${base[@]}" --asr "$M/oido_v2b.tnm" --phon "$M/phonemizer_trim.bin" --beam 8 --topk 8
run v2a_b2       "${base[@]}" --asr "$M/oido_v2a.tnm" --phon "$M/phonemizer_trim.bin" --beam 2 --topk 3
run v2a_b4       "${base[@]}" --asr "$M/oido_v2a.tnm" --phon "$M/phonemizer_trim.bin" --beam 4 --topk 6
run v2a_b8       "${base[@]}" --asr "$M/oido_v2a.tnm" --phon "$M/phonemizer_trim.bin" --beam 8 --topk 8
run v2b_fullphon "${base[@]}" --asr "$M/oido_v2b.tnm" --phon "$M/phonemizer.bin"
run v2b_t2       "${base[@]}" --asr "$M/oido_v2b.tnm" --phon "$M/phonemizer_trim.bin" --threads 2
run v2a_b4_t2    "${base[@]}" --asr "$M/oido_v2a.tnm" --phon "$M/phonemizer_trim.bin" --threads 2 --beam 4 --topk 6

# reference kernels: the upstream portable C (QACC emulation), to show what the NEON path buys
echo "### v2b_refkernels" | tee -a "$out/summary.txt"
"$here/build/pi_voice_bench_ref" "${base[@]}" --asr "$M/oido_v2b.tnm" --phon "$M/phonemizer_trim.bin" >"$out/v2b_refkernels.log"
grep -E 'FIRST_AUDIO|SELFTEST' "$out/v2b_refkernels.log" | tee -a "$out/summary.txt"

# sustained run: the ESP32 configuration on a loop, sampled every 2 s
# PAR=4 runs four copies at once (all cores busy: the thermal worst case for a house that also runs other work)
par="${PAR:-1}"
echo "### sustained ${sustain}s x $par (v2a beam 4, as a heavier case)" | tee -a "$out/summary.txt"
for i in $(seq 2 "$par"); do
  "$B" "${base[@]}" --asr "$M/oido_v2a.tnm" --phon "$M/phonemizer_trim.bin" --beam 4 --topk 6 --sustain "$sustain" >"$out/sustain_$i.log" &
done
"$B" "${base[@]}" --asr "$M/oido_v2a.tnm" --phon "$M/phonemizer_trim.bin" --beam 4 --topk 6 --sustain "$sustain" >"$out/sustain.log" &
pid=$!
echo "t_s,temp_c,arm_mhz,throttled,cpu0,cpu1,cpu2,cpu3,rss_kb" >"$out/sustain_monitor.csv"
read_stat() { awk '/^cpu[0-9]/ {print $2+$3+$4+$6+$7+$8, $2+$3+$4+$5+$6+$7+$8}' /proc/stat; }
prev=$(read_stat); t0=$(date +%s)
while kill -0 $pid 2>/dev/null; do
  sleep 2
  cur=$(read_stat)
  loads=$(paste <(echo "$prev") <(echo "$cur") | awk '{d=$4-$2; printf "%s%.0f", (NR>1 ? "," : ""), (d>0 ? 100*($3-$1)/d : 0)}' | paste -sd, -)
  prev=$cur
  temp=$(awk '{print $1/1000}' /sys/class/thermal/thermal_zone0/temp 2>/dev/null || true)
  mhz=$(vcgencmd measure_clock arm 2>/dev/null | awk -F= '{printf "%.0f", $2/1e6}' || true)
  thr=$(vcgencmd get_throttled 2>/dev/null | cut -d= -f2 || true)
  rss=$(awk '/VmRSS/ {print $2}' /proc/$pid/status 2>/dev/null || echo "")
  echo "$(( $(date +%s) - t0 )),$temp,$mhz,$thr,$loads,$rss" >>"$out/sustain_monitor.csv"
done
wait || true
tail -3 "$out/sustain.log" | tee -a "$out/summary.txt"
awk -F, 'NR>1 {if ($2>m) m=$2; if (mn==""||$3<mn) mn=$3; t=$4} END {print "max temp " m " C | min ARM clock " mn " MHz | last get_throttled " t}' \
  "$out/sustain_monitor.csv" | tee -a "$out/summary.txt"
echo "results in $out"
