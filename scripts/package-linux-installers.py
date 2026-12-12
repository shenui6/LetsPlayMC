"""Package the same tested Linux bundle for dpkg and rpm."""
import argparse
import re
import shutil
import subprocess
import tempfile
from pathlib import Path


def run(*args):
    return subprocess.check_output(args, text=True).strip()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--arch', choices=['amd64', 'arm64'], required=True)
    parser.add_argument('--version', required=True)
    args = parser.parse_args()
    if not re.fullmatch(r'\d+\.\d+\.\d+(?:-dev\.\d+)?', args.version):
        parser.error('Invalid release version')
    rpm_arch = {'amd64': 'x86_64', 'arm64': 'aarch64'}[args.arch]
    if run('dpkg', '--print-architecture') != args.arch or run('uname', '-m') != rpm_arch:
        raise SystemExit('Host architecture differs from requested package architecture')
    dist = Path('dist').resolve()
    bundle = dist / f'LetsPlayMC-Linux-{args.arch}'
    basename = f'LetsPlayMC-{args.version}-Linux-{args.arch}'
    base, _, dev = args.version.partition('-')
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        root = tmp / 'root'
        shutil.copytree(bundle, root / 'opt/letsplaymc', symlinks=True)
        (root / 'opt/letsplaymc/.letsplaymc-managed').touch()
        (root / 'usr/bin').mkdir(parents=True)
        command = root / 'usr/bin/LetsPlayMC'
        command.write_text('#!/bin/sh\nexec /opt/letsplaymc/LetsPlayMC.sh "$@"\n')
        command.chmod(0o755)
        desktop = 'io.shenshui6.LetsPlayMC.desktop'
        icon = 'usr/share/icons/hicolor/scalable/apps/io.shenshui6.LetsPlayMC.svg'
        (root / 'usr/share/applications').mkdir(parents=True)
        (root / icon).parent.mkdir(parents=True)
        shutil.copy2(Path('packaging') / desktop, root / 'usr/share/applications' / desktop)
        shutil.copy2('assets/icon.svg', root / icon)
        (root / 'DEBIAN').mkdir()
        deb_version = f'{base}~{dev}' if dev else base
        (root / 'DEBIAN/control').write_text(
            f'Package: letsplaymc\nVersion: {deb_version}\nArchitecture: {args.arch}\n'
            'Maintainer: shenshui6\nSection: games\nPriority: optional\nDepends: libc6 (>= 2.36)\n'
            'Description: Native Minecraft server manager\n')
        deb = dist / (basename + '.deb')
        run('dpkg-deb', '--root-owner-group', '--build', str(root), str(deb))
        if run('dpkg-deb', '-f', str(deb), 'Architecture') != args.arch:
            raise SystemExit('DEB architecture verification failed')
        shutil.rmtree(root / 'DEBIAN')
        spec = tmp / 'letsplaymc.spec'
        release = '0.' + dev if dev else '1'
        spec.write_text(f'''Name: letsplaymc
Version: {base}
Release: {release}
Summary: Native Minecraft server manager
License: MIT
AutoReqProv: no
Requires: glibc >= 2.36
%global debug_package %{{nil}}
%global __os_install_post %{{nil}}
%description
Manage Minecraft servers on your desktop.
%install
mkdir -p %{{buildroot}}
cp -a "{root}/." %{{buildroot}}/
%files
/opt/letsplaymc
/usr/bin/LetsPlayMC
/usr/share/applications/{desktop}
/{icon}
''')
        run('rpmbuild', '-bb', '--target', rpm_arch, '--define', f'_topdir {tmp}', str(spec))
        artifact, = (tmp / 'RPMS' / rpm_arch).glob('*.rpm')
        rpm = dist / (basename + '.rpm')
        shutil.copy2(artifact, rpm)
        if run('rpm', '-qp', '--qf', '%{ARCH}', str(rpm)) != rpm_arch:
            raise SystemExit('RPM architecture verification failed')


if __name__ == '__main__':
    main()
