"""Actor inventory must preserve namespace identity and uncertainty."""
import unittest
from actor_identities import inventory


def actor(name, kind='ZombieType', **data):
    return {'objclass': kind, 'aliases': [name], 'objdata': {'TypeName': name, **data}}


class ActorIdentityTest(unittest.TestCase):
    def test_local_definition_is_not_a_shared_registry_match(self):
        docs = [{'objects': [actor('basic')]}]
        result = inventory(docs, ['PACKAGES/LEVELS/A.RTON'], {'plants': [], 'zombies': ['basic']})
        self.assertEqual(result['registry']['zombies'][0]['status'], 'unmapped')
        self.assertEqual(result['actors'][0]['scope'], 'package')

    def test_duplicate_shared_name_stays_ambiguous(self):
        docs = [{'objects': [actor('basic'), actor('basic')]}]
        result = inventory(docs, ['PACKAGES/ZOMBIETYPES.RTON'], {'plants': [], 'zombies': ['basic']})
        self.assertEqual(result['registry']['zombies'][0]['status'], 'ambiguous_name')
        self.assertEqual(len(result['actors']), 2)

    def test_exact_name_candidate_is_not_claimed_as_verified_behavior(self):
        docs = [{'objects': [actor('pea', 'PlantType', PlantFramework='CustomPea')]}]
        result = inventory(docs, ['PACKAGES/PLANTTYPES.RTON'], {'plants': ['pea'], 'zombies': []})
        self.assertEqual(result['registry']['plants'][0]['status'], 'unique_name_candidate')
        self.assertFalse(result['registry']['plants'][0]['behavior_verified'])
        self.assertEqual(result['actors'][0]['objdata']['PlantFramework'], 'CustomPea')

    def test_missing_properties_stay_explicit(self):
        result = inventory([{'objects': [actor('basic')]}], ['PACKAGES/ZOMBIETYPES.RTON'], {'plants': [], 'zombies': []})
        self.assertEqual(result['actors'][0]['properties']['status'], 'absent')

    def test_unobserved_is_not_declared_unreachable(self):
        result = inventory([{'objects': [actor('basic')]}], ['PACKAGES/ZOMBIETYPES.RTON'], {'plants': [], 'zombies': []})
        self.assertEqual(result['actors'][0]['reachability'], 'not_observed_by_module_rtid')

    def test_module_reference_reachability_keeps_target_identity(self):
        docs = [{'objects': [{'objclass': 'LevelDefinition', 'objdata': {'Modules': ['RTID(basic@ZombieTypes)']}}]},
                {'objects': [actor('basic')]}]
        result = inventory(docs, ['PACKAGES/LEVELS/A.RTON', 'PACKAGES/ZOMBIETYPES.RTON'],
                           {'plants': [], 'zombies': []}, [('a_1', 0)])
        self.assertEqual(result['actors'][0]['observed_from_levels'], ['a_1'])
        self.assertEqual(result['actors'][0]['reachability'], 'observed_by_module_rtid')


if __name__ == '__main__':
    unittest.main()
