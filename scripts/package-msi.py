"""Build an architecture-specific WiX installer from the portable payload."""
import argparse
import hashlib
import re
import struct
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path


def machine(path):
    with path.open('rb') as file:
        file.seek(60)
        file.seek(struct.unpack('<I', file.read(4))[0])
        if file.read(4) != b'PE\0\0':
            raise ValueError(f'Invalid PE binary: {path.name}')
        return struct.unpack('<H', file.read(2))[0]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--arch', required=True, choices=['amd64', 'arm64'])
    parser.add_argument('--version', required=True)
    parser.add_argument('--wix', required=True, type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r'\d+\.\d+\.\d+(?:-dev\.\d+)?', args.version):
        parser.error('Invalid MSI version')
    source = Path('dist/LetsPlayMC-Windows').resolve()
    code = {'amd64': 0x8664, 'arm64': 0xaa64}[args.arch]
    for path in source.rglob('*'):
        if path.suffix.lower() in ('.dll', '.exe') and machine(path) != code:
            raise SystemExit(f'Wrong architecture: {path.name}')
    wix = ET.Element('Wix', xmlns='http://wixtoolset.org/schemas/v4/wxs')
    base, _, dev = args.version.partition('-')
    upgrades = {
        ('amd64', False): 'a42ca7cf-9ed6-4cca-bac0-548a3232677e',
        ('amd64', True): '75cf9055-8ee8-46c4-a595-cfaef28dc37c',
        ('arm64', False): '2b14877b-16c5-423e-85ec-5374aca7032c',
        ('arm64', True): 'f0e7a8f9-76b6-4c6a-952e-b78f07619e05',
    }
    name = 'LetsPlayMC Dev' if dev else 'LetsPlayMC'
    pkg = ET.SubElement(wix, 'Package', Name=name, Manufacturer='shenshui6', Version=base,
                        UpgradeCode=upgrades[args.arch, bool(dev)], Scope='perMachine')
    ET.SubElement(pkg, 'MajorUpgrade', DowngradeErrorMessage='A newer version is already installed.',
                  AllowSameVersionUpgrades='yes' if dev else 'no')
    ET.SubElement(pkg, 'MediaTemplate', EmbedCab='yes')
    std = ET.SubElement(pkg, 'StandardDirectory', Id='ProgramFiles64Folder')
    root = ET.SubElement(std, 'Directory', Id='INSTALLFOLDER', Name=name + ' ' + args.arch)
    menu = ET.SubElement(pkg, 'StandardDirectory', Id='ProgramMenuFolder')
    feature = ET.SubElement(pkg, 'Feature', Id='Complete', Level='1')

    def add_files(folder, parent):
        for path in sorted(folder.iterdir()):
            suffix = hashlib.sha256(path.relative_to(source).as_posix().encode()).hexdigest()[:24]
            if path.is_dir():
                add_files(path, ET.SubElement(parent, 'Directory', Id='d' + suffix, Name=path.name))
            else:
                comp = ET.SubElement(parent, 'Component', Id='c' + suffix, Guid='*', Bitness='always64')
                ET.SubElement(comp, 'File', Id='f' + suffix, Source=str(path), KeyPath='yes')
                ET.SubElement(feature, 'ComponentRef', Id='c' + suffix)

    add_files(source, root)
    marker = Path('build/.letsplaymc-managed').resolve()
    marker.touch()
    managed = ET.SubElement(root, 'Component', Id='PackageManaged', Guid='*', Bitness='always64')
    ET.SubElement(managed, 'File', Id='PackageManagedMarker', Source=str(marker), KeyPath='yes')
    ET.SubElement(feature, 'ComponentRef', Id='PackageManaged')
    shortcut = ET.SubElement(menu, 'Component', Id='StartMenuShortcut', Guid='*')
    ET.SubElement(shortcut, 'Shortcut', Id='Launch', Name=name + ' (' + args.arch + ')',
                  Target='[INSTALLFOLDER]LetsPlayMC.exe', WorkingDirectory='INSTALLFOLDER')
    ET.SubElement(shortcut, 'RegistryValue', Root='HKMU', Key=f'Software\\shenshui6\\{name}',
                  Name=args.arch, Type='integer', Value='1', KeyPath='yes')
    ET.SubElement(feature, 'ComponentRef', Id='StartMenuShortcut')
    script = Path('build/LetsPlayMC.wxs')
    ET.ElementTree(wix).write(script, encoding='utf-8', xml_declaration=True)
    subprocess.run([str(args.wix.resolve()), 'build', str(script), '-arch',
                    'x64' if args.arch == 'amd64' else 'arm64', '-o',
                    f'dist/LetsPlayMC-{args.version}-Windows-{args.arch}.msi'], check=True)


if __name__ == '__main__':
    main()
