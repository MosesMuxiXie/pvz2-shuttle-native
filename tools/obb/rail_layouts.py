"""Project only declared RailcartProperties; retain original objects and failures."""
from __future__ import annotations

import re


def layouts_from_requirements(requirements: list[dict], documents: list[dict]) -> list[dict]:
    layouts = []
    for requirement in requirements:
        declared = [row for row in requirement['declared'] if row.get('objclass') == 'RailcartProperties'
                    and row['status'] == 'resolved']
        if not declared:
            continue
        row = {'id': requirement['id'], 'source': requirement['source'], 'carts': [], 'rails': [],
               'modules': [], 'unsupported': [], 'approximate': [], 'ignored': [], 'conversions': [],
               'railcar_types': []}
        if len(declared) > 1:
            # A level may carry several rail modules; carts and rails stay tagged
            # with their module index, so the runtime can keep them apart.
            row['approximate'].append(f'{len(declared)} RailcartProperties modules merged by module index')

        def coordinate(value, pointer, maximum, bucket='unsupported'):
            if isinstance(value, str) and re.fullmatch(r'-?\d+', value):
                row['conversions'].append({'pointer': pointer, 'source': value, 'integer': int(value)})
                value = int(value)
            if type(value) is not int or not 0 <= value <= maximum:
                row[bucket].append(f'{pointer}: unsupported coordinate {value!r}')
                return None
            return value

        for index, declaration in enumerate(declared):
            target = declaration['targets'][0]
            obj = documents[target['document']]['objects'][target['index']]
            if obj['objclass'] != 'RailcartProperties':
                raise ValueError(f"Stale requirement target for {requirement['id']}")
            data = obj['objdata']
            row['modules'].append({'reference': declaration['reference'], 'target': target, 'objdata': data})
            # The shipped key is spelled RailcarType; both spellings appear in
            # archived dumps, so read it instead of flagging it as unconsumed.
            rail_type = data.get('RailcarType', data.get('RailcartType'))
            if rail_type is not None:
                row['railcar_types'].append({'module': index, 'value': rail_type})
            unknown = set(data) - {'RailcarType', 'RailcartType', 'Railcarts', 'Rails'}
            if unknown:
                row['unsupported'].append(f'module {index}: unconsumed fields {sorted(unknown)}')
            for n, cart in enumerate(data.get('Railcarts', [])):
                pointer = f'/modules/{index}/objdata/Railcarts/{n}'
                row['carts'].append({'module': index, 'col': coordinate(cart.get('Column'), pointer + '/Column', 8),
                                     'row': coordinate(cart.get('Row'), pointer + '/Row', 4)})
            for n, rail in enumerate(data.get('Rails', [])):
                pointer = f'/modules/{index}/objdata/Rails/{n}'
                # A rail outside the board cannot be drawn or ridden, so it is
                # recorded and dropped instead of failing the whole level. A cart
                # outside the board still fails, because it would have nowhere to go.
                col = coordinate(rail.get('Column'), pointer + '/Column', 8, bucket='ignored')
                start = coordinate(rail.get('RowStart'), pointer + '/RowStart', 4, bucket='ignored')
                end = coordinate(rail.get('RowEnd'), pointer + '/RowEnd', 4, bucket='ignored')
                if col is None or start is None or end is None:
                    continue
                if start > end:
                    row['approximate'].append(f'{pointer}: normalized descending rail bounds; direction unverified')
                    start, end = end, start
                row['rails'].append({'module': index, 'col': col, 'row_start': start, 'row_end': end})
        if not row['unsupported']:
            for cart in row['carts']:
                if not any(rail['module'] == cart['module'] and rail['col'] == cart['col'] and
                           rail['row_start'] <= cart['row'] <= rail['row_end'] for rail in row['rails']):
                    row['unsupported'].append(f'cart at ({cart["col"]},{cart["row"]}) has no containing rail')
        layouts.append(row)
    return layouts
