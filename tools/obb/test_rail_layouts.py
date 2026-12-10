"""Rail layout projection: modules, consumed fields and out-of-board coordinates."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools' / 'obb'))

from rail_layouts import layouts_from_requirements  # noqa: E402


def requirement(rid: str, modules: list[dict]) -> dict:
    """One requirement whose declarations all point into the same document."""
    declared = []
    objects = []
    for index, data in enumerate(modules):
        declared.append({'objclass': 'RailcartProperties', 'status': 'resolved',
                         'reference': ['Shared', f'Rail{index}'],
                         'targets': [{'document': 0, 'index': index}]})
        objects.append({'objclass': 'RailcartProperties', 'objdata': data})
    return ({'id': rid, 'source': {'offset': 4096, 'length': 8192, 'blob_sha256': 'a' * 64},
             'declared': declared}, [{'objects': objects}])


def only_layout(modules: list[dict]) -> dict:
    req, docs = requirement('level_x', modules)
    layouts = layouts_from_requirements([req], docs)
    assert len(layouts) == 1
    return layouts[0]


class RailLayoutTest(unittest.TestCase):

    def test_two_modules_stay_separated_and_do_not_block(self):
        layout = only_layout([
            {'RailcarType': 'railcart_cowboy', 'Railcarts': [{'Column': 7, 'Row': 1}],
             'Rails': [{'Column': 7, 'RowStart': 1, 'RowEnd': 2}]},
            {'RailcarType': 'railcart_cowboy', 'Railcarts': [{'Column': 0, 'Row': 1}],
             'Rails': [{'Column': 0, 'RowStart': 0, 'RowEnd': 2}]},
        ])
        self.assertEqual(layout['unsupported'], [])
        self.assertEqual([(c['module'], c['col']) for c in layout['carts']], [(0, 7), (1, 0)])
        self.assertEqual([(r['module'], r['col']) for r in layout['rails']], [(0, 7), (1, 0)])
        self.assertTrue(any('2 RailcartProperties modules' in note for note in layout['approximate']))

    def test_railcar_type_is_consumed(self):
        layout = only_layout([{'RailcarType': 'railcart_cowboy',
                               'Railcarts': [{'Column': 1, 'Row': 0}],
                               'Rails': [{'Column': 1, 'RowStart': 0, 'RowEnd': 1}]}])
        self.assertEqual(layout['unsupported'], [])
        self.assertEqual(layout['railcar_types'], [{'module': 0, 'value': 'railcart_cowboy'}])

    def test_unknown_field_still_blocks(self):
        layout = only_layout([{'Railcarts': [], 'Rails': [], 'Mystery': 1}])
        self.assertTrue(any('unconsumed fields' in note for note in layout['unsupported']))

    def test_out_of_board_rail_is_recorded_and_dropped(self):
        layout = only_layout([{'Railcarts': [{'Column': 1, 'Row': 1}],
                               'Rails': [{'Column': 1, 'RowStart': 0, 'RowEnd': 3},
                                         {'Column': 9, 'RowStart': 1, 'RowEnd': 3}]}])
        self.assertEqual(layout['unsupported'], [])
        self.assertEqual([r['col'] for r in layout['rails']], [1])
        self.assertTrue(any('Column' in note and '9' in note for note in layout['ignored']))

    def test_row_end_five_costs_its_cart(self):
        layout = only_layout([{'Railcarts': [{'Column': 2, 'Row': 2}],
                               'Rails': [{'Column': 2, 'RowStart': 2, 'RowEnd': 5}]}])
        self.assertTrue(any('RowEnd' in note for note in layout['ignored']))
        self.assertTrue(any('no containing rail' in note for note in layout['unsupported']))

    def test_out_of_board_cart_blocks(self):
        layout = only_layout([{'Railcarts': [{'Column': 9, 'Row': 1}], 'Rails': []}])
        self.assertTrue(any('Column' in note and 'unsupported coordinate' in note
                            for note in layout['unsupported']))
        self.assertFalse(any('Column' in note for note in layout['ignored']))

    def test_string_coordinates_are_converted_and_recorded(self):
        layout = only_layout([{'Railcarts': [{'Column': '3', 'Row': '1'}],
                               'Rails': [{'Column': '3', 'RowStart': '0', 'RowEnd': '2'}]}])
        self.assertEqual(layout['unsupported'], [])
        self.assertEqual(layout['carts'][0]['col'], 3)
        self.assertEqual(len(layout['conversions']), 5)  # cart col/row + rail col/start/end


if __name__ == '__main__':
    unittest.main()
