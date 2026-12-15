#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Inspect the actual bundled DLLs; never trust the name of a downloaded build."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import subprocess

COMPONENTS = ('avcodec', 'avdevice', 'avfilter', 'avformat', 'avutil', 'swresample', 'swscale')
MEDIA_COMPONENTS = {'avcodec', 'avformat', 'avutil', 'swresample', 'swscale'}
ABI_PROFILES = ((62, 62, 11, 62, 60, 6, 9), (63, 63, 12, 63, 61, 7, 10))
DLL_NAME = re.compile(r'(' + '|'.join(COMPONENTS) + r')-\d+\.dll', re.IGNORECASE)
APP_LOCAL_FFMPEG_DEPENDENCIES = {'libvpl.dll'}


def select_profile(dependents):
    imports = {name for line in dependents.splitlines()
               if DLL_NAME.fullmatch(name := line.strip().lower())}
    for versions in ABI_PROFILES:
        profile = {f'{prefix}-{major}.dll': prefix for prefix, major in zip(COMPONENTS, versions)}
        required = {name for name, prefix in profile.items() if prefix in MEDIA_COMPONENTS}
        if required <= imports <= profile.keys():
            return profile
    raise ValueError(f'Unknown or mixed FFmpeg imports from Qt Multimedia: {sorted(imports)}')


def dump_dependents(path):
    result = subprocess.run(['dumpbin', '/NOLOGO', '/DEPENDENTS', str(path)],
                            check=True, capture_output=True, text=True, errors='replace')
    return result.stdout


def profile_for_plugin(plugin):
    return select_profile(dump_dependents(plugin))


def required_app_local_runtime(bin_dir, profile):
    # System32 may contain vendor DLLs installed by drivers. They are not an SDK input.
    return sorted({name for library in profile for line in dump_dependents(bin_dir / library).splitlines()
                   if (name := line.strip().lower()) in APP_LOCAL_FFMPEG_DEPENDENCIES})


def verify_app_local_runtime(package, required):
    if not required:
        return
    expected = {package / 'bin' / name for name in required}
    actual = {path.with_name(path.name.lower()) for path in package.rglob('*')
              if path.name.lower() in required and path.is_file()}
    if actual != expected:
        raise ValueError(f'FFmpeg app-local dependencies must appear once in bin: '
                         f'missing={sorted(expected - actual)}, unexpected={sorted(actual - expected)}')


def verify_files(package, profile):
    expected = {package / 'bin' / name for name in profile}
    actual = {path.with_name(path.name.lower()) for path in package.rglob('*')
              if DLL_NAME.fullmatch(path.name) and path.is_file()}
    if actual != expected:
        raise ValueError(f'FFmpeg DLL set does not match selected ABI: '
                         f'missing={sorted(expected - actual)}, unexpected={sorted(actual - expected)}')


def verify_package(package, profile):
    verify_files(package, profile)
    root = package / 'bin'
    verify_app_local_runtime(package, required_app_local_runtime(root, profile))
    rows = []
    with os.add_dll_directory(str(root)):
        for name, prefix in profile.items():
            library = ctypes.CDLL(str(root / name))
            get_license = getattr(library, prefix + '_license')
            get_configuration = getattr(library, prefix + '_configuration')
            get_license.restype = get_configuration.restype = ctypes.c_char_p
            license_text = get_license().decode()
            configuration = get_configuration().decode()
            if ('nonfree' in license_text.lower() or 'unredistributable' in license_text.lower()
                    or '--enable-nonfree' in configuration):
                raise ValueError(f'Refusing nonredistributable FFmpeg DLL: {name}: {license_text}')
            if license_text != 'GPL version 3 or later':
                raise ValueError(f'Unexpected FFmpeg license, review before distribution: {name}: {license_text}')
            rows.append({'file': name, 'license': license_text, 'configuration': configuration})
    if len({row['configuration'] for row in rows}) != 1:
        raise ValueError('FFmpeg runtime DLLs report different build configurations')
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('package', type=Path, nargs='?')
    group.add_argument('--list-for-plugin', type=Path)
    parser.add_argument('--ffmpeg-root', type=Path, help='also inspect the selected FFmpeg runtime imports')
    args = parser.parse_args()
    if args.ffmpeg_root and not args.list_for_plugin:
        parser.error('--ffmpeg-root requires --list-for-plugin')
    try:
        if args.list_for_plugin:
            profile = profile_for_plugin(args.list_for_plugin.resolve())
            if args.ffmpeg_root:
                print(json.dumps({'ffmpeg': list(profile), 'appLocalRuntime': required_app_local_runtime(
                    args.ffmpeg_root.resolve() / 'bin', profile)}))
            else:
                print(json.dumps(list(profile)))
        else:
            package = args.package.resolve()
            profile = profile_for_plugin(package / 'plugins/multimedia/ffmpegmediaplugin.dll')
            print(json.dumps(verify_package(package, profile), indent=2))
    except (ValueError, OSError, AttributeError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
