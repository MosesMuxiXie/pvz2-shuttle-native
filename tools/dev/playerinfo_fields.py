"""Offline, version-pinned PlayerInfo registration candidates; never migrate values."""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re

BASE_SHA256 = '3529dd6cdd3a3b92187cc8584c42903106f20083a43f6d6311713f43a4cff944'
INTEGER = re.compile(r'(?:0x[0-9a-fA-F]+|[0-9]+)\Z')
CALL = re.compile(r'\(param_1,param_2,abStack_60,([^,]+),[A-Za-z_]\w*\);')
ASSIGNMENT = re.compile(r'abStack_60\[([0-9]+)\]\s*=\s*([^;]+);')
LABELS = {'int', 'float', 'str', 'bool', 'list', 'dict', 'NoneType'}


def integer(text):
    value = text.strip()
    return int(value, 16 if value.startswith('0x') else 10) if INTEGER.fullmatch(value) else None


def extract_fields(text: str) -> list[dict]:
    fields, start = [], 0
    for call in CALL.finditer(text):
        segment = text[start:call.start()]
        assignments = list(ASSIGNMENT.finditer(segment))
        slots, reasons = {}, []
        for assignment in assignments:
            value = integer(assignment[2])
            slots[int(assignment[1])] = value if value is not None and 0 <= value <= 255 else None
        # Only the straight-line literal subset is evidence; no branch or C execution.
        if assignments:
            first_line = segment.rfind('\n', 0, assignments[0].start()) + 1
            key_setup = segment[first_line:]
            prefix = segment[:assignments[0].start()]
            # A guard can start on the preceding line, before the first byte store.
            boundary = max(prefix.rfind(';'), prefix.rfind('}')) + 1
            guard = prefix[boundary:]
            if re.search(r'\b(if|else|switch|goto|while|for)\b', guard + key_setup):
                reasons.append('control_flow_in_key_setup')
            # Compound/indexed/indirect writes or calls using this buffer are outside
            # the literal subset. Ignore none of them while retaining old bytes.
            if 'abStack_60' in ASSIGNMENT.sub('', key_setup):
                reasons.append('unrecognized_buffer_use_in_key_setup')
        header = slots.get(0)
        key = None
        if header is None or header & 1 or not 2 <= header <= 28:
            reasons.append('unsupported_or_missing_sso_length')
        else:
            count = header // 2
            payload = [slots.get(index) for index in range(1, count + 1)]
            if any(value is None for value in payload) or slots.get(count + 1) != 0:
                reasons.append('missing_or_nonliteral_key_bytes_or_terminator')
            elif not re.fullmatch(rb'[A-Za-z0-9_]+', bytes(payload)):
                reasons.append('unsupported_key_characters')
            elif not reasons:
                key = bytes(payload).decode('ascii')
        offset = integer(call[1])
        if offset is None or not 0 <= offset < 0x558:
            reasons.append('unsupported_member_offset')
        fields.append({'key': key, 'status': 'unresolved' if reasons else 'resolved',
                       'member_offset': offset, 'code_line': text.count('\n', 0, call.start()) + 1,
                       'type_calls': [line.strip() for line in segment.splitlines()
                                      if '*param_1 + ' in line and '0x68' not in line],
                       'reasons': reasons})
        start = call.end()
    if len(fields) != text.count('(param_1,param_2,abStack_60,'):
        raise ValueError('Unparsed registration call; source format changed')
    keys = Counter(field['key'] for field in fields if field['key'] is not None)
    offsets = Counter(field['member_offset'] for field in fields if field['member_offset'] is not None)
    for field in fields:
        if field['key'] is not None and keys[field['key']] > 1:
            field['reasons'].append('duplicate_key')
        if field['member_offset'] is not None and offsets[field['member_offset']] > 1:
            field['reasons'].append('duplicate_member_offset')
        if any(reason.startswith('duplicate_') for reason in field['reasons']):
            field['status'] = 'ambiguous'
    return fields


def compare_schema(fields, keys_and_types) -> dict:
    if not isinstance(keys_and_types, dict) or any(
            not isinstance(key, str) or not isinstance(kind, str) or kind not in LABELS
            for key, kind in keys_and_types.items()):
        raise ValueError('Expected keys and type labels, never save values')
    keys = {row['key'] for row in fields if row['status'] == 'resolved'}
    sample = set(keys_and_types)
    return {'sample_keys': len(sample), 'sample_registered': len(sample & keys),
            'sample_unmapped': sorted(sample - keys), 'registered_not_observed': sorted(keys - sample),
            'sample_types': keys_and_types, 'migration_verified': False}


def verify_source(code: str, source: dict, binary_sha256: str):
    if binary_sha256 != BASE_SHA256 or source.get('binary_sha256') != BASE_SHA256:
        raise ValueError('Wrong base binary fingerprint')
    if source.get('code_sha256') != hashlib.sha256(code.encode('utf-8')).hexdigest():
        raise ValueError('Decompiled text fingerprint mismatch')
    for key, expected in {'image_base': '0x100000', 'rtti_rva': '0x27fae20',
                          'registration_rva': '0x1bf2560'}.items():
        if source.get(key) != expected:
            raise ValueError(f'Unsupported source identity: {key}')
    if not code.startswith('---- 1bf2560 01cf2560 11812 ----') or 'process: timeout' in code:
        raise ValueError('Missing completed registration decompile')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('code', 'binary', 'source', 'schema', 'out', 'report'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    code = args.code.read_bytes().decode('utf-8')
    source = json.loads(args.source.read_text(encoding='utf-8'))
    verify_source(code, source, hashlib.sha256(args.binary.read_bytes()).hexdigest())
    schema = json.loads(args.schema.read_text(encoding='utf-8'))
    objects = schema['objects']
    if len(objects) != 1 or objects[0]['class'] != 'PlayerInfo':
        raise ValueError('Expected one PlayerInfo type summary')
    fields = extract_fields(code)
    if len(fields) != 85:
        raise ValueError('Expected 85 registrations for this binary/class')
    comparison = compare_schema(fields, objects[0]['keys_and_types'])
    result = {'source': source, 'extractor_sha256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
              'extraction': 'literal assignments in inferred Ghidra C; not symbolic execution',
              'fields': fields, 'comparison': comparison,
              'limitations': ['Member offsets describe the original ARM64 object, never desktop layout.',
                              'Resolved keys/types do not establish field meaning or migration eligibility.']}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    states = dict(Counter(row['status'] for row in fields))
    lines = ['# Android PlayerInfo 字段证据', '',
             f'注册调用 {len(fields)}；提取状态 {states}；真实样本键 {comparison["sample_keys"]}，已关联 {comparison["sample_registered"]}。', '',
             '来源为精确指纹的 APK 基库。键/成员偏移是静态候选；未知和重复声明保留，不执行反编译 C，不推断货币或进度含义。',
             'ARM64偏移不能用作桌面C++对象布局；本表不含私人字段值，migration_verified=false。', '',
             '| 键 | 原对象偏移 | 状态 | 反编译行 | 未支持原因 |', '| --- | --- | --- | --- | --- |']
    lines += [f'| {row["key"] or "未知"} | {hex(row["member_offset"]) if row["member_offset"] is not None else "未知"} | {row["status"]} | {row["code_line"]} | {", ".join(row["reasons"])} |' for row in fields]
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print(json.dumps({'registrations': len(fields), 'states': states,
                      'sample_registered': comparison['sample_registered'],
                      'sample_unmapped': comparison['sample_unmapped'], 'migration_verified': False}))


if __name__ == '__main__':
    main()
