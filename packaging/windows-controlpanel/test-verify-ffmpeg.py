#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('verify_ffmpeg', Path(__file__).with_name('verify-ffmpeg.py'))
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

FFMPEG8 = 'avformat-62.dll\navcodec-62.dll\nswresample-6.dll\nswscale-9.dll\navutil-60.dll'
FFMPEG9 = 'avformat-63.dll\navcodec-63.dll\nswresample-7.dll\nswscale-10.dll\navutil-61.dll'


class VerifyFFmpegTest(unittest.TestCase):
    def test_selects_legacy_or_current_abi_by_imports(self):
        self.assertEqual(module.select_profile(FFMPEG8)['avdevice-62.dll'], 'avdevice')
        report = 'File Type: DLL\n' + ''.join(f'    {name.upper()}\n' for name in FFMPEG9.splitlines())
        self.assertEqual(module.select_profile(report)['avfilter-12.dll'], 'avfilter')

    def test_rejects_missing_and_mixed_imports(self):
        for invalid in (FFMPEG9.replace('avutil-61.dll', ''), FFMPEG9 + '\navdevice-62.dll',
                        FFMPEG9.replace('avcodec-63.dll', 'avcodec-62.dll'), 'Qt6Core.dll'):
            with self.subTest(invalid=invalid), self.assertRaisesRegex(ValueError, 'Unknown or mixed'):
                module.select_profile(invalid)

    def test_rejects_missing_unselected_and_duplicate_packaged_files(self):
        with tempfile.TemporaryDirectory() as temporary:
            package = Path(temporary)
            bin_dir = package / 'bin'
            bin_dir.mkdir()
            profile = module.select_profile(FFMPEG9)
            for library in profile:
                (bin_dir / library).touch()
            module.verify_files(package, profile)
            for extra in (bin_dir / 'swscale-9.dll', package / 'avutil-61.dll'):
                extra.touch()
                with self.assertRaisesRegex(ValueError, 'unexpected=\\[[^]]'):
                    module.verify_files(package, profile)
                extra.unlink()
            (bin_dir / 'avutil-61.dll').unlink()
            with self.assertRaisesRegex(ValueError, 'missing=\\[[^]]'):
                module.verify_files(package, profile)

    def test_onevpl_only_required_when_selected_dlls_import_it(self):
        for imports in (FFMPEG8, FFMPEG9):
            profile = module.select_profile(imports)
            bin_dir = Path('bin')
            with patch.object(module, 'dump_dependents', return_value='USER32.dll'):
                self.assertEqual(module.required_app_local_runtime(bin_dir, profile), [])
            with patch.object(module, 'dump_dependents', side_effect=lambda path: (
                    'Image dependencies:\n    LIBVPL.DLL' if path.name.startswith('avcodec-') else 'User32.dll')):
                self.assertEqual(module.required_app_local_runtime(bin_dir, profile), ['libvpl.dll'])

    def test_missing_and_duplicate_onevpl_are_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            package = Path(temporary)
            bin_dir = package / 'bin'
            bin_dir.mkdir()
            module.verify_app_local_runtime(package, [])
            with self.assertRaisesRegex(ValueError, 'missing=.*libvpl'):
                module.verify_app_local_runtime(package, ['libvpl.dll'])
            (bin_dir / 'libvpl.dll').touch()
            module.verify_app_local_runtime(package, ['libvpl.dll'])
            (package / 'libvpl.dll').touch()
            with self.assertRaisesRegex(ValueError, 'unexpected=.*libvpl'):
                module.verify_app_local_runtime(package, ['libvpl.dll'])


if __name__ == '__main__':
    unittest.main()
