"""A data baseline includes its data record and external core, not only its APK."""
import unittest
from unittest.mock import patch

import env_common as E


class ReferenceBaselineTest(unittest.TestCase):
    def setUp(self):
        self.config = {
            'Android': {'Package': 'game', 'ObbPath': '/reference.obb',
                        'PatchPath': '/core.so', 'DataVersionPath': '/data-version'},
            'Reference': {'VersionName': '26.10.1', 'VersionCode': '460',
                          'ApkSha256': 'apk', 'ObbBytes': 99, 'ObbSha256': 'obb',
                          'DataVersion': '460.9', 'ExternalCoreSha256': 'core'},
        }

    def identity(self, data='460.9', core='core'):
        def adb(_config, *args, **kwargs):
            if args[:3] == ('shell', 'dumpsys', 'package'):
                return 'versionName=26.10.1 versionCode=460'
            if args[:3] == ('shell', 'pm', 'path'):
                return 'package:/base.apk'
            if args[:2] == ('shell', 'sha256sum'):
                digest = {'/base.apk': 'apk', '/reference.obb': 'obb', '/core.so': core}[args[2]]
                return digest + '  ' + args[2] if digest else ''
            if args[:2] == ('shell', 'stat'):
                return '99'
            if args[:2] == ('shell', 'cat'):
                return data
            return 'device-details'
        with patch.object(E, 'adb', side_effect=adb):
            return E.identity(self.config, verify_obb=True)

    def test_current_group_matches(self):
        self.assertEqual(self.identity()['baseline_mismatches'], {})

    def test_old_data_record_is_refused_even_when_obb_matches(self):
        result = self.identity(data='460.1')['baseline_mismatches']
        self.assertEqual(result['data_version_record'], {'expected': '460.9', 'actual': '460.1'})

    def test_another_external_core_is_refused(self):
        result = self.identity(core='different')['baseline_mismatches']
        self.assertEqual(result['external_core_sha256']['actual'], 'different')

    def test_missing_external_core_is_refused(self):
        self.assertIn('external_core_sha256', self.identity(core='')['baseline_mismatches'])

    def test_missing_data_record_is_refused(self):
        self.assertIn('data_version_record', self.identity(data='')['baseline_mismatches'])

    def test_legacy_config_can_still_be_inspected(self):
        self.config['Reference'].pop('DataVersion')
        self.config['Reference'].pop('ExternalCoreSha256')
        self.assertEqual(self.identity(data='460.1', core='other')['baseline_mismatches'], {})


if __name__ == '__main__':
    unittest.main()
