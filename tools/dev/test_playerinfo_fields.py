"""Conservative extraction must not turn stale stack bytes into evidence."""
import unittest

from playerinfo_fields import extract_fields, compare_schema, verify_source, BASE_SHA256


CALL = '  (**(code **)(*param_1 + 0x68))(param_1,param_2,abStack_60,{offset},uVar45);\n'
N = '''  abStack_60[2] = 0;
  abStack_60[0] = 2;
  abStack_60[1] = 0x6e;
  uVar45 = (**(code **)(*param_1 + 0x38))(param_1,5,1);
'''


class ReflectionFieldsTest(unittest.TestCase):
    def test_literal_key_and_decimal_offset(self):
        field, = extract_fields(N + CALL.format(offset=200))
        self.assertEqual((field['key'], field['member_offset'], field['status']), ('n', 200, 'resolved'))
        self.assertIn('(param_1,5,1)', field['type_calls'][0])
        self.assertGreater(field['code_line'], 0)

    def test_compiler_temporary_name_does_not_hide_a_registration(self):
        field, = extract_fields(N + CALL.format(offset=168).replace('uVar45', 'uVar47'))
        self.assertEqual(field['key'], 'n')

    def test_shorter_key_has_no_stale_suffix(self):
        code = 'abStack_60[0] = 4; abStack_60[1] = 114; abStack_60[2] = 115; abStack_60[3] = 0;'
        fields = extract_fields(code + CALL.format(offset='0xc0') + N + CALL.format(offset='0xa8'))
        self.assertEqual([f['key'] for f in fields], ['rs', 'n'])

    def test_missing_byte_does_not_inherit_previous_key(self):
        fields = extract_fields(N + CALL.format(offset=168) +
                               'abStack_60[0] = 2; abStack_60[2] = 0;' + CALL.format(offset=200))
        self.assertIsNone(fields[1]['key'])
        self.assertEqual(fields[1]['status'], 'unresolved')

    def test_nonliteral_overwrite_invalidates_literal(self):
        field, = extract_fields(N + 'abStack_60[1] = bVar9;' + CALL.format(offset=168))
        self.assertIsNone(field['key'])

    def test_conditional_key_write_is_not_executed_symbolically(self):
        field, = extract_fields(N + 'if (condition) { abStack_60[1] = 99; }' + CALL.format(offset=168))
        self.assertIsNone(field['key'])

    def test_condition_before_first_assignment_does_not_escape_validation(self):
        for code in ('if (condition) {\n' + N + '}\n', 'if (condition)\n' + N):
            with self.subTest(code=code):
                field, = extract_fields(code + CALL.format(offset=168))
                self.assertIsNone(field['key'])

    def test_unrecognized_buffer_use_cannot_keep_stale_literals(self):
        for write in ('abStack_60[1] ^= bVar9;', 'abStack_60[iVar3] = bVar9;',
                      'memcpy(abStack_60, source, 3);'):
            with self.subTest(write=write):
                field, = extract_fields(N + write + CALL.format(offset=168))
                self.assertIsNone(field['key'])

    def test_rejects_bad_length_or_terminator(self):
        for broken in (N.replace('[0] = 2', '[0] = 3'), N.replace('[0] = 2', '[0] = 32'),
                       N.replace('[0] = 2', '[0] = 0'), N.replace('[2] = 0', '[2] = 1'),
                       N.replace('abStack_60[2] = 0;', '')):
            with self.subTest(code=broken):
                self.assertEqual(extract_fields(broken + CALL.format(offset=168))[0]['status'], 'unresolved')

    def test_duplicate_key_and_offset_are_ambiguous(self):
        for code in (N + CALL.format(offset=168) + N + CALL.format(offset=200),
                     N + CALL.format(offset=168) + N.replace('0x6e', '0x63') + CALL.format(offset=168)):
            fields = extract_fields(code)
            self.assertTrue(all(f['status'] == 'ambiguous' for f in fields))

    def test_schema_reports_unknown_and_keeps_semantics_unverified(self):
        report = compare_schema(extract_fields(N + CALL.format(offset=168)), {'n': 'str', 'c': 'int'})
        self.assertEqual(report['sample_unmapped'], ['c'])
        self.assertEqual(report['sample_registered'], 1)
        self.assertFalse(report['migration_verified'])
        with self.assertRaises(ValueError):
            compare_schema([], {'n': 'PRIVATE_SENTINEL'})

    def test_source_hash_mismatch_is_rejected(self):
        import hashlib
        code = '---- 1bf2560 01cf2560 11812 ----\n'
        source = dict(binary_sha256=BASE_SHA256, code_sha256=hashlib.sha256(code.encode()).hexdigest(),
                      image_base='0x100000', rtti_rva='0x27fae20', registration_rva='0x1bf2560')
        verify_source(code, source, BASE_SHA256)
        for key in ('binary_sha256', 'code_sha256', 'image_base', 'registration_rva'):
            broken = {**source, key: 'incorrect'}
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify_source(code, broken, BASE_SHA256)


if __name__ == '__main__':
    unittest.main()
