"""Build an architecture-specific WiX installer from the portable payload."""
import argparse
import hashlib
import re
import struct
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path


WIX_VERSION = '5.0.2'
UI_EXTENSION = 'WixToolset.UI.wixext'
UTIL_EXTENSION = 'WixToolset.Util.wixext'
ROOT = Path(__file__).resolve().parent.parent


def rtf_license(path):
    text = (ROOT / 'LICENSE').read_text(encoding='utf-8')
    text = text.replace('\\', r'\\').replace('{', r'\{').replace('}', r'\}')
    path.write_text(r'{\rtf1\ansi ' + r'\par '.join(text.splitlines()) + '}', encoding='ascii')


def add_install_options(pkg, menu_arch, app_name, arch):
    registration_key = fr'Software\shenshui6\{app_name}\{arch}'
    # Windows resolves the fixed prefix plus this user-selectable name in Win+R.
    alias_prefix = ('LetsPlayMC-Dev-' if app_name.endswith(' Dev') else 'LetsPlayMC-') + arch + '-'
    default_name = 'Launch'
    ET.SubElement(pkg, 'Property', Id='LPMC_DESKTOP', Value='1', Secure='yes')
    ET.SubElement(pkg, 'Property', Id='LPMC_ALIAS', Value=default_name, Secure='yes')
    saved_alias = ET.SubElement(pkg, 'Property', Id='LPMC_SAVED_ALIAS', Secure='yes')
    ET.SubElement(saved_alias, 'RegistrySearch', Id='SavedLaunchName', Root='HKLM',
                  Key=registration_key, Name='LaunchName', Type='raw', Bitness='always64')
    ET.SubElement(pkg, 'SetProperty', Id='LPMC_ALIAS', Value='[LPMC_SAVED_ALIAS]',
                  After='AppSearch', Sequence='both', Condition='Installed AND LPMC_SAVED_ALIAS')
    # Keep the name to a single registry key and a valid Windows executable name.
    invalid_chars = '\\/<>:"|?*'
    valid = 'LPMC_ALIAS AND ' + ' AND '.join(f'(NOT (LPMC_ALIAS >< "{c}"))'
                                            if c != '"' else '(NOT (LPMC_ALIAS >< QUOTE))'
                                            for c in invalid_chars)
    ET.SubElement(pkg, 'Property', Id='QUOTE', Value='"')
    ET.SubElement(pkg, 'Launch', Condition=f'Installed OR ({valid})',
                  Message='Enter a valid Windows launch name without path separators or reserved characters.')
    ET.SubElement(pkg, 'Property', Id='WIXUI_EXITDIALOGOPTIONALCHECKBOXTEXT', Value='Launch LetsPlayMC')
    ET.SubElement(pkg, 'Property', Id='WIXUI_EXITDIALOGOPTIONALCHECKBOX', Value='1')
    ET.SubElement(pkg, 'Property', Id='WixShellExecTarget', Value='[#LetsPlayMCExecutable]')
    ET.SubElement(pkg, 'CustomAction', Id='LaunchLetsPlayMC', BinaryRef='Wix4UtilCA_' + menu_arch,
                  DllEntry='WixShellExec', Impersonate='yes', Return='ignore')
    ui = ET.SubElement(pkg, 'UI')

    def publish(dialog, control, event, value, condition='1', **attributes):
        ET.SubElement(ui, 'Publish', Dialog=dialog, Control=control, Event=event,
                      Value=value, Condition=condition, **attributes)

    # The standard directory dialog runs its path validation first. For a valid
    # path the highest-order NewDialog event opens our extra page.
    publish('InstallDirDlg', 'Next', 'NewDialog', 'InstallOptionsDlg',
            'WIXUI_DONTVALIDATEPATH OR WIXUI_INSTALLDIR_VALID="1"', Order='5')
    publish('VerifyReadyDlg', 'Back', 'NewDialog', 'InstallOptionsDlg', 'NOT Installed', Order='5')
    publish('InstallOptionsDlg', 'Back', 'NewDialog', 'InstallDirDlg')
    publish('InstallOptionsDlg', 'Next', 'NewDialog', 'VerifyReadyDlg', valid)
    publish('InstallOptionsDlg', 'Cancel', 'SpawnDialog', 'CancelDlg')
    publish('ExitDialog', 'Finish', 'DoAction', 'LaunchLetsPlayMC',
            'WIXUI_EXITDIALOGOPTIONALCHECKBOX = 1 AND NOT Installed')

    dialog = ET.SubElement(ui, 'Dialog', Id='InstallOptionsDlg', Width='370', Height='270',
                           Title='[ProductName] Setup')

    def control(control_id, kind, x, y, width, height, **attributes):
        return ET.SubElement(dialog, 'Control', Id=control_id, Type=kind, X=str(x), Y=str(y),
                             Width=str(width), Height=str(height), **attributes)

    control('Title', 'Text', 20, 15, 330, 17, Text='{\\WixUI_Font_Title}Installation options')
    control('Desktop', 'CheckBox', 20, 50, 325, 16, Property='LPMC_DESKTOP', CheckBoxValue='1',
            Text='Create a desktop shortcut')
    control('AliasLabel', 'Text', 20, 85, 325, 15, Text='Name for the Windows launch entry:')
    control('Alias', 'Edit', 20, 104, 326, 18, Property='LPMC_ALIAS', Text='{40}')
    control('AliasHelp', 'Text', 20, 130, 326, 24,
            Text=f'Open Win+R and run {alias_prefix}your-name.exe after installation.')
    control('AliasError', 'Text', 20, 159, 326, 25,
            Text='Enter a name without path separators or Windows reserved characters.',
            HideCondition=valid, ShowCondition=f'NOT ({valid})')
    control('Back', 'PushButton', 180, 243, 56, 17, Text='&Back')
    control('Next', 'PushButton', 236, 243, 56, 17, Text='&Next', Default='yes',
            EnableCondition=valid, DisableCondition=f'NOT ({valid})')
    control('Cancel', 'PushButton', 304, 243, 56, 17, Text='Cancel', Cancel='yes')
    return registration_key, alias_prefix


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
    wix = ET.Element('Wix', xmlns='http://wixtoolset.org/schemas/v4/wxs',
                     attrib={'xmlns:ui': 'http://wixtoolset.org/schemas/v4/wxs/ui'})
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
    license_file = Path('build/LetsPlayMC-License.rtf').resolve()
    license_file.parent.mkdir(parents=True, exist_ok=True)
    rtf_license(license_file)
    ET.SubElement(pkg, 'WixVariable', Id='WixUILicenseRtf', Value=str(license_file))
    ET.SubElement(pkg, 'ui:WixUI', Id='WixUI_InstallDir', InstallDirectory='INSTALLFOLDER')
    registration_key, alias_prefix = add_install_options(pkg,
        'X64' if args.arch == 'amd64' else 'A64', name, args.arch)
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
                file_id = 'LetsPlayMCExecutable' if path == source / 'LetsPlayMC.exe' else 'f' + suffix
                ET.SubElement(comp, 'File', Id=file_id, Source=str(path), KeyPath='yes')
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
    desktop = ET.SubElement(pkg, 'StandardDirectory', Id='DesktopFolder')
    desktop_shortcut = ET.SubElement(desktop, 'Component', Id='DesktopShortcut', Guid='*',
                                     Condition='LPMC_DESKTOP = 1')
    ET.SubElement(desktop_shortcut, 'Shortcut', Id='LaunchFromDesktop', Name=name + ' (' + args.arch + ')',
                  Target='[#LetsPlayMCExecutable]', WorkingDirectory='INSTALLFOLDER')
    ET.SubElement(desktop_shortcut, 'RegistryValue', Root='HKMU', Key=registration_key,
                  Name='DesktopShortcut', Type='integer', Value='1', KeyPath='yes')
    ET.SubElement(feature, 'ComponentRef', Id='DesktopShortcut')
    launch_entry = ET.SubElement(root, 'Component', Id='RegisterLaunchName', Guid='*', Bitness='always64')
    ET.SubElement(launch_entry, 'RegistryValue', Root='HKLM', Key=registration_key,
                  Name='LaunchName', Type='string', Value='[LPMC_ALIAS]', KeyPath='yes')
    ET.SubElement(launch_entry, 'RegistryValue', Root='HKLM',
                  Key=fr'Software\Microsoft\Windows\CurrentVersion\App Paths\{alias_prefix}[LPMC_ALIAS].exe',
                  Type='string', Value='[#LetsPlayMCExecutable]')
    ET.SubElement(feature, 'ComponentRef', Id='RegisterLaunchName')
    script = Path('build/LetsPlayMC.wxs')
    ET.ElementTree(wix).write(script, encoding='utf-8', xml_declaration=True)
    wix_path = str(args.wix.resolve())
    subprocess.run([wix_path, 'extension', 'add', *(f'{ext}/{WIX_VERSION}' for ext in
                                                  (UI_EXTENSION, UTIL_EXTENSION))], check=True)
    subprocess.run([wix_path, 'build', str(script), '-ext', UI_EXTENSION, '-ext', UTIL_EXTENSION, '-arch',
                    'x64' if args.arch == 'amd64' else 'arm64', '-o',
                    f'dist/LetsPlayMC-{args.version}-Windows-{args.arch}.msi'], check=True)


if __name__ == '__main__':
    main()
