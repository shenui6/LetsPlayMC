#!/usr/bin/env bash
set -euo pipefail
version=${1:?usage: build-arch-package.sh VERSION FRPC_PATH}
frpc=${2:?usage: build-arch-package.sh VERSION FRPC_PATH}
root=$(cd "$(dirname "$0")/.." && pwd)
work="$root/packaging/arch"
pkgver=${version//-/_}
[[ -f "$frpc" ]] || { echo "FRPC binary missing: $frpc" >&2; exit 1; }
mkdir -p "$work"
rm -f "$work"/*.pkg.tar.zst "$work"/LetsPlayMC-*.tar.gz "$work"/frpc "$work"/PKGBUILD
git -C "$root" -c safe.directory="$root" archive --format=tar.gz --prefix=LetsPlayMC/ -o "$work/LetsPlayMC-${pkgver}.tar.gz" HEAD
cp "$frpc" "$work/frpc"
sed -e "s/@PKGVER@/${pkgver}/g" -e "s/@APP_VERSION@/${version}/g" "$work/PKGBUILD.in" > "$work/PKGBUILD"
chmod 755 "$work/frpc"
if [[ $(id -u) -eq 0 ]]; then
  useradd --create-home --shell /bin/bash builder 2>/dev/null || true
  chown -R builder:builder "$work"
  su builder -s /bin/bash -c "cd '$work' && makepkg --syncdeps --clean --force --noconfirm"
else
  (cd "$work" && makepkg --syncdeps --clean --force --noconfirm)
fi
