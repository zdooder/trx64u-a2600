#!/usr/bin/env bash
# Build the Atari 2600 as a large core. This repo is checked out at
# TRX64U-MultiCore/cores/a2600. Vivado's working directory is that tree's host/.
# The host HDL is the copy in mono/host/; nothing under host/ is edited.
# Run it with bash, not sh.
#
#   bash cores/a2600/build.sh [--checkout-platform] [--build-dir <name under host/>] [--stop synth|place|route]
#   bash cores/a2600/build.sh --app --sdk <trx64-sdk-x.y.z.tar.gz> [--out <dir>]
#   bash cores/a2600/build.sh --pack-cor --bit host/build_mono_a2600/a2600_mono.bit --app-bin <a2600.app> [--out <dir>]
#
# The bitstream lands in host/<build-dir> of the TRX64U checkout (default
# host/build_mono_a2600): a2600_mono.bit, timing.rpt, utilization*.rpt,
# route_status.rpt, vivado.log. Exit 1 when there is no bitstream or the setup
# slack is negative. A TRX64U HEAD other than the commit in mono/host/FROM is
# an error, and that checkout is left as it is. --checkout-platform detaches
# it at that commit when no tracked file is modified. cores/a2600 is untracked
# in that tree; if the path is tracked, the switch is refused.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CORE=a2600
BUILD="build_mono_$CORE" STOP=route PACK=0 PACKCOR=0 APP=0 SDK="" BIT="" APPBIN="" OUT="" CHECKOUT=0
while [ $# -gt 0 ]; do
  case "$1" in
    --checkout-platform) CHECKOUT=1; shift;;
    --build-dir) BUILD="$2"; shift 2;;
    --stop) STOP="$2"; shift 2;;
    --pack) PACK=1; shift;;
    --pack-cor) PACKCOR=1; shift;;
    --app) APP=1; shift;;
    --sdk) SDK="$2"; shift 2;;
    --bit) BIT="$2"; shift 2;;
    --app-bin) APPBIN="$2"; shift 2;;
    --out) OUT="$2"; shift 2;;
    -h|--help) sed -n '2,17p' "$0"; exit 0;;
    *) echo "unknown option $1" >&2; exit 2;;
  esac
done

if [ "$(basename "$HERE")" != a2600 ] || [ "$(basename "$(dirname "$HERE")")" != cores ]; then
  echo "build.sh: check this repo out at <TRX64U-MultiCore>/cores/a2600" >&2
  echo "  git clone https://github.com/Jondalar/TRX64U-MultiCore.git" >&2
  echo "  git clone <this-repo> TRX64U-MultiCore/cores/a2600" >&2
  exit 1
fi
ROOT="$(cd "$HERE/../.." && pwd)"
[ -n "$OUT" ] || OUT="$ROOT/dist"
export TRX_CORE_DESC="$HERE/mono/core.toml"

pin="$(sed -n 's/.* at commit \([0-9a-f][0-9a-f]*\).*/\1/p' "$HERE/mono/host/FROM" | head -1)"
[ -n "$pin" ] || { echo "build.sh: mono/host/FROM does not name a commit" >&2; exit 1; }
git -C "$ROOT" rev-parse --is-inside-work-tree >/dev/null 2>&1 || { echo "build.sh: $ROOT is not a git checkout" >&2; exit 1; }
head_rev="$(git -C "$ROOT" rev-parse HEAD)"
full="$(git -C "$ROOT" rev-parse --verify "${pin}^{commit}" 2>/dev/null || true)"
if [ -z "$full" ]; then
  echo "build.sh: the TRX64U checkout does not contain host-snapshot commit $pin" >&2
  echo "  mono/host was copied from that commit. Check it out in the TRX64U tree." >&2
  exit 1
fi
if [ "$full" != "$head_rev" ]; then
  if [ "$CHECKOUT" != 1 ]; then
    echo "build.sh: TRX64U HEAD is ${head_rev:0:12}; mono/host/FROM is $pin (${full:0:12})" >&2
    echo "  Pass --checkout-platform to detach the TRX64U checkout at $pin, or check it out yourself." >&2
    exit 1
  fi
  if [ -n "$(git -C "$ROOT" ls-files -- "cores/a2600")" ]; then
    echo "build.sh: cores/a2600 is tracked in the TRX64U tree. --checkout-platform would replace it." >&2
    exit 1
  fi
  dirty="$(git -C "$ROOT" status --porcelain --untracked-files=no)"
  if [ -n "$dirty" ]; then
    echo "build.sh: TRX64U has local changes to tracked files. --checkout-platform leaves them in place." >&2
    printf '%s\n' "$dirty" | head -20 >&2
    exit 1
  fi
  echo "build.sh: detaching TRX64U at $pin"
  git -C "$ROOT" checkout --detach "$full"
fi

for p in tools/vivado_lib.tcl tools/core_toml.py cores/common/av_port.v vendor/icepi/hdmi/audio_sample_packet.sv host; do
  [ -e "$ROOT/$p" ] || { echo "build.sh: missing $ROOT/$p" >&2; exit 1; }
done

if [ "$APP" = 1 ]; then
  [ -n "$SDK" ] || { echo "--app needs --sdk <trx64-sdk-x.y.z.tar.gz>" >&2; exit 2; }
  exec "$ROOT/tools/sdk_core_app.sh" "$SDK" "$CORE" "$OUT"
fi

if [ "$PACK" = 1 ]; then
  [ -n "$BIT" ] && [ -n "$APPBIN" ] || { echo "--pack needs --bit and --app-bin" >&2; exit 2; }
  g="$(git -C "$HERE" rev-parse --short=8 HEAD)"
  exec "$ROOT/tools/pack_cfw_mc.sh" --core "$CORE" --bit "$BIT" --app-bin "$APPBIN" \
    --id "$(git -C "$HERE" rev-parse --abbrev-ref HEAD | tr '/' '-')-$g" --bit-commit "$g" --app-commit "$g" --out "$OUT"
fi

if [ "$PACKCOR" = 1 ]; then
  [ -n "$BIT" ] && [ -n "$APPBIN" ] || { echo "--pack-cor needs --bit and --app-bin" >&2; exit 2; }
  g="$(git -C "$HERE" rev-parse --short=8 HEAD)"
  exec "$ROOT/tools/pack_large_cor.sh" --id "$CORE" --name "$(python3 "$ROOT/tools/core_toml.py" get "$CORE" name)" \
    --version "$(python3 "$ROOT/tools/core_toml.py" get "$CORE" version)" --bit "$BIT" --app-bin "$APPBIN" \
    --sizes "$HERE/app/sdk.toml" \
    --bit-commit "$g" --app-commit "$g" --out "$OUT"
fi

[ "$(python3 "$ROOT/tools/core_toml.py" get "$CORE" delivery)" = cfw ] || { echo "$CORE: $TRX_CORE_DESC does not say delivery = \"cfw\"" >&2; exit 1; }
[ -d "$ROOT/vendor/gideon/fpga" ] || { echo "vendor/gideon is missing: run tools/vendor_gideon.sh in the TRX64U tree first" >&2; exit 1; }
if ! command -v vivado >/dev/null 2>&1; then
  settings=/opt/Xilinx/Vivado/2024.1/settings64.sh
  if [ -f "$settings" ]; then
    echo "build.sh: sourcing $settings"
    # shellcheck disable=SC1090
    . "$settings"
  fi
fi
command -v vivado >/dev/null 2>&1 || {
  echo "build.sh: vivado is not on PATH, and /opt/Xilinx/Vivado/2024.1/settings64.sh is absent." >&2
  echo "  Run this script inside vivado-env:2024.1, from the TRX64U root:" >&2
  echo "  docker run --rm -v \"\$PWD\":/src -w /src vivado-env:2024.1 bash cores/a2600/build.sh [options]" >&2
  exit 1
}
b="$ROOT/host/$BUILD"
rm -rf "${b:?}"; mkdir -p "$b"
envs=()
while IFS= read -r e; do [ -z "$e" ] || envs+=("$e"); done < <(python3 "$ROOT/tools/core_toml.py" env "$CORE")
export HOME="${HOME_VIVADO:-/tmp/vivado-home}"; mkdir -p "$HOME"
(cd "$ROOT/host" && env TRX_BUILD="$BUILD" TRX_STOP="$STOP" ${envs[@]+"${envs[@]}"} \
   vivado -mode batch -nojournal -log "$BUILD/vivado.log" -source "../cores/$CORE/mono/build_mono.tcl")
bit="$b/${CORE}_mono.bit"
if [ "$STOP" = route ]; then
  [ -f "$bit" ] && [ -f "$b/timing.rpt" ] || { echo "no bitstream; see $b/vivado.log" >&2; exit 1; }
  wns="$({ grep -A2 'WNS(ns)' "$b/timing.rpt" || true; } | sed -n 3p | awk '{print $1}')"
  echo "WNS $wns ns"
  awk -v w="${wns:-0}" 'BEGIN { exit !(w < 0) }' && { echo "timing failed" >&2; exit 1; }
  echo "$bit"
fi
