from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import demo


class DemoConfigTests(unittest.TestCase):
    def test_info_enables_the_real_birth_gate_with_chinese_locale(self):
        expected = {"show_age_gate": True, "show_terms_update": False,
                    "show_ads_consent": False, "language": "zh"}
        info = demo.build_consent_info(expected)
        import json
        self.assertEqual(json.loads(info), expected)


if __name__ == "__main__":
    unittest.main()
