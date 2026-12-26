#!/usr/bin/env bash
# Disposable compositor, home, runtime directory and bus. Never uses the host KWin bus.
set -euo pipefail
dir=$(cd -- "$(dirname -- "$0")" && pwd)
if [[ -z "${STRATA_TEST_ROOT-}" || "${1-}" != "--inside-private-bus" ]]; then
    for program in dbus-run-session kwin_wayland stratactl python3; do
        command -v "$program" >/dev/null || { echo "Missing $program"; exit 1; }
    done
    root=$(mktemp -d)
    trap 'rm -rf -- "$root"' EXIT
    mkdir -m700 "$root/home" "$root/runtime" "$root/config"
    env -i PATH="$PATH" HOME="$root/home" XDG_RUNTIME_DIR="$root/runtime" \
        XDG_CONFIG_HOME="$root/config" STRATA_TEST_ROOT="$root" LANG=C.UTF-8 \
        LIBGL_ALWAYS_SOFTWARE=1 QT_QUICK_BACKEND=software \
        dbus-run-session -- bash "$dir/nested.sh" --inside-private-bus
    exit
fi
cd "$STRATA_TEST_ROOT"
probe="$dir/strata-test-window"
[[ -x "$probe" ]] || { echo "Install the build with testing enabled"; exit 1; }
kwin_wayland --virtual --width 1440 --height 900 --no-lockscreen --socket strata-virtual >kwin.log 2>&1 &
compositor=$!
children=()
cleanup() {
    result=$?
    trap - EXIT
    if ((result)); then tail -n 60 kwin.log; fi
    for p in "${children[@]}" "$compositor"; do kill "$p" 2>/dev/null || true; done
    wait || true
    exit "$result"
}
trap cleanup EXIT
export WAYLAND_DISPLAY=strata-virtual QT_QPA_PLATFORM=wayland
for i in {1..80}; do
    kill -0 "$compositor" || exit 1
    if [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && stratactl load >status.log 2>&1; then break; fi
    sleep 0.15
done
stratactl status
for id in 1 2 3 4; do
    "$probe" "Sample $id" >"win$id" &
    children+=("$!")
    sleep 0.18
done
sleep 0.6
python3 - <<'PY'
import json, subprocess, time


def command(*args):
    return subprocess.check_output(['stratactl', *args],text=True).strip()
def windows():
    return json.loads(command('inspect'))
def settled(mode,visible):
    for _ in range(50):
        time.sleep(.1)
        s=json.loads(command('status'))
        r=windows()
        if len(r)!=4:continue
        shown=[x for x in r if not x[-1]]
        if s['mode']!=mode or len(shown)!=visible:continue
        if mode=='floating':return r
        if s['count']!=4:continue
        if any(x<0 or y<0 or w<=0 or h<=0 or x+w>1441 or y+h>901 for x,y,w,h,_ in shown):continue
        if all(a[0]+a[2]<=b[0]+1 or b[0]+b[2]<=a[0]+1 or a[1]+a[3]<=b[1]+1 or b[1]+b[3]<=a[1]+1 for i,a in enumerate(shown) for b in shown[i+1:]):return r
    raise RuntimeError((s,r))
before=settled("floating",4)
for m,n in [('dwindle',4),('master',4),('grid',4),('columns',4),('rows',4),('centered',4),('monocle',1),('scrolling',2)]:
    command('layout',m)
    print(m, settled(m,n))
for _ in range(4):
    old=json.loads(command("status"))["focus"]
    command('right')
    time.sleep(.16)
    settled('scrolling',2)
    assert json.loads(command('status'))['focus']!=old
command('recover')
time.sleep(.45)
after=settled('floating',4)
assert all(abs(a[2]-b[2])<=1 and abs(a[3]-b[3])<=1 for a,b in zip(before,after)),(before,after)
command('disable')
print('PASS: native load, nine layouts, column navigation, size restoration and unload')
PY
