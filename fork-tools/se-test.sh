#!/bin/bash
# Run SurrealEngine unattended: window kept in the background (never focused),
# input ignored, audio to a null sink, optionally VR through the Monado simulator.
#
#   fork-tools/se-test.sh [--vr] [--game "Unreal Gold"] [--time 60] [--gdb] [-- engine args...]
#
# Output goes to stdout/stderr. Needs: kwin-bg (~/.local/bin), pactl, monado-service for --vr.
set -u
repo=$(cd "$(dirname "$0")/.." && pwd)
game="Unreal Gold"; secs=60; vr=0; gdb=0
while [ $# -gt 0 ]; do
  case $1 in
    --vr) vr=1 ;;
    --game) game=$2; shift ;;
    --time) secs=$2; shift ;;
    --gdb) gdb=1 ;;
    --) shift; break ;;
    *) break ;;
  esac
  shift
done

sysdir="$repo/build/$game/System"
# The pk3 (UI theme/resources) and the video library must match the binary.
for f in SurrealEngine SurrealEngine.pk3 libSurrealVideo.so; do
  cp -f "$repo/build/$f" "$sysdir/$f" || exit 1
done

pactl list short sinks | grep -q se_null || pactl load-module module-null-sink sink_name=se_null >/dev/null
export PULSE_SINK=se_null ALSOFT_DRIVERS=pulse SE_AUTOLAUNCH=0 SE_NO_INPUT=1

monado_pid=
if [ $vr = 1 ]; then
  export SE_VR=1 XR_RUNTIME_JSON=/usr/share/openxr/1/openxr_monado.json
  log=$(mktemp -t monado.XXXX.log)
  # stdin must be a pipe, or monado-service exits at startup
  (sleep $((secs + 30)) | QWERTY_ENABLE=1 exec monado-service >"$log" 2>&1) &
  monado_pid=$!
  sleep 3
  echo "monado log: $log"
else
  export SE_VR=0
fi
trap '[ -n "$monado_pid" ] && pkill -x monado-service' EXIT

cd "$sysdir"
if [ $gdb = 1 ]; then
  kwin-bg run surreal timeout "$secs" gdb -q -batch -ex run -ex "bt 30" -ex quit --args ./SurrealEngine "$@"
else
  kwin-bg run surreal timeout "$secs" ./SurrealEngine "$@"
fi
