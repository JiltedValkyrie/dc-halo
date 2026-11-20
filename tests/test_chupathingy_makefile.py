"""POC build selection, dry-run only: no target compilation or game assets."""
import unittest
from tests.test_mp_makefile import MAKE, dry, compiles

@unittest.skipUnless(MAKE, 'GNU make unavailable')
class POCBuild(unittest.TestCase):
    def test_off_does_not_link_new_runtime(self):
        text=dry('mp-elf')
        self.assertNotIn('-DDCE_CHUPATHINGY_POC=1',text)
        for name in ('opence_authority','opence_prediction','opence_weapons','opence_reports'):
            self.assertNotIn('build/mp/'+name+'.o',text)

    def test_on_compiles_and_links_runtime_owners(self):
        text=dry('mp-elf',None,'MP_CHUPATHINGY=1')
        objects=compiles(text)
        for name in ('level','menu','menu_net','gameplay','weapon','opence_tick',
                     'opence_authority','opence_prediction','opence_weapons','opence_reports'):
            self.assertIn('-DDCE_CHUPATHINGY_POC=1',objects['build/mp/'+name+'.o'])
        links=[line for line in text.splitlines() if line.startswith('kos-cc') and ' -c ' not in line]
        self.assertEqual(len(links),1)
        for name in ('opence_tick','opence_control','opence_authority','opence_prediction','opence_weapons','opence_reports'):
            self.assertEqual(links[0].split().count('build/mp/'+name+'.o'),1)

    def test_rejects_contradictory_options(self):
        for args in (('MP_CHUPATHINGY=1','MP_OPENCE=0'),
                     ('MP_CHUPATHINGY=1','MP_OPENCE_WORLD_PROBE=0'),
                     ('MP_CHUPATHINGY=2',)):
            with self.subTest(args=args), self.assertRaises(AssertionError):
                dry('mp-elf',None,*args)

    def test_no_disc_packages_a_list_certificate(self):
        """The game list is plain HTTP (2026-11-19): neither image runs the certificate tool, crossplay on or off."""
        for target in ('mp-disc', 'disc'):
            for args in ((), ('MP_CHUPATHINGY=1',)):
                text = dry(target, None, *args)
                self.assertNotIn('prepare_crossplay_ca', text)
                self.assertNotIn('XPLISTCA', text)

    def test_crossplay_disc_packages_official_servers_file_from_config_only(self):
        command = 'tools/net/prepare_crossplay_pins.py --disc '
        self.assertNotIn(command, dry('mp-disc'))
        enabled = dry('mp-disc', None, 'MP_CHUPATHINGY=1', 'XP_OFFICIAL_PINS_FILE=/private/xppins.cfg')
        self.assertIn(command, enabled)
        self.assertIn('build/mp/crossplay --pins "/private/xppins.cfg" >> build/mp/exec_files.txt', enabled)
        self.assertLess(enabled.index(command), enabled.index(r"$(tr -d '\r' < build/mp/exec_files.txt)"))
        objects = compiles(dry('mp-elf', None, 'MP_CHUPATHINGY=1'))
        self.assertIn('build/mp/crossplay_official.o', objects)

    def test_single_image_disc_packages_the_pins_like_mp_disc(self):
        """#249: the full image (`make disc`) took no pins file, so a crossplay image had no official server."""
        pins = 'tools/net/prepare_crossplay_pins.py --disc '
        self.assertNotIn(pins, dry('disc'))
        on = dry('disc', None, 'MP_CHUPATHINGY=1', 'XP_OFFICIAL_PINS_FILE=/private/xppins.cfg')
        self.assertIn('build/crossplay --pins "/private/xppins.cfg" >> build/exec_files.txt', on)
        listing = on.index('> build/exec_files.txt')   # mp_exec_image writes the file first, the pins tool appends
        self.assertLess(listing, on.index(pins))
        self.assertLess(on.index(pins), on.index(r"$(tr -d '\r' < build/exec_files.txt)"))

    def test_single_image_disc_without_pins_file(self):
        on = dry('disc', None, 'MP_CHUPATHINGY=1', 'XP_OFFICIAL_PINS_FILE=')
        self.assertIn('--pins ""', on)   # the tool warns and ships no official server

if __name__=='__main__': unittest.main()
