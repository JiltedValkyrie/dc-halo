"""S3-25: no network service runs as the user owning the master key, and the kit's paths agree. Text only, nothing is installed."""
from pathlib import Path
import re
import shutil
import subprocess
import unittest

KIT = Path(__file__).resolve().parent/'kit'
NETWORK = {'halo-gateway': 'halo-gateway', 'halo-relay': 'halo-relay', 'halo-enroll': 'halo-enroll', 'halo-ingress': 'halo-ingress'}


class Users(unittest.TestCase):
    def test_network_services_cannot_reach_private(self):
        for unit, user in NETWORK.items():
            text = (KIT/f'{unit}.service').read_text()
            self.assertIn(f'User={user}\n', text)
            self.assertIn('InaccessiblePaths=/var/lib/halo/private\n', text)
            self.assertNotRegex(text, r'/var/lib/halo/private/\S', unit)
            writable = re.search(r'ReadWritePaths=(.*)', text)
            if writable:
                self.assertNotIn('/var/lib/halo ', writable[1]+' ', unit)

    def test_directory_keeps_the_master_key(self):
        text = (KIT/'halo-directory.service').read_text()
        self.assertIn('User=halo\n', text)
        self.assertIn('--key /var/lib/halo/private/master.key', text)
        self.assertIn('--enrollment-token-file /var/lib/halo/private/enrollment.token', text)
        self.assertNotIn('SupplementaryGroups', text)

    def test_shared_day_count_is_group_writable(self):
        for unit in ('halo-gateway', 'halo-enroll'):
            self.assertIn('UMask=0007', (KIT/f'{unit}.service').read_text())

    def test_sign_up_env_has_no_bridge_secret(self):
        text = (KIT/'gateway-env.sh').read_text()
        block = text[text.index('Sign-up needs only'):]
        self.assertNotIn('BRIDGE', block)

    def test_gateway_and_sign_up_share_the_policy_files(self):
        rows = [dict(re.findall(r'Environment=(HALO_PUBLIC_ENROLL_\w+)=(\S+)', (KIT/f'{u}.service').read_text())) for u in ('halo-gateway', 'halo-enroll')]
        self.assertEqual(rows[0], rows[1])
        self.assertEqual(len(rows[0]), 3)

    def test_migration_table_targets_exist_in_layout(self):
        table = re.search(r'<<ROW\n(.*?)\nROW', (KIT/'migrate-users.sh').read_text(), re.S)[1]
        install = (KIT/'install.sh').read_text()
        for row in table.splitlines():
            folder = row.split()[1].replace('$root', '/var/lib/halo').rsplit('/', 1)[0]
            self.assertIn(folder, install)

    def test_shell_parses(self):
        bash = shutil.which('bash')
        if not bash:
            self.skipTest('needs bash')
        for name in ('install.sh', 'migrate-users.sh', 'gateway-env.sh', 'cutover/worker.sh'):
            subprocess.run([bash, '-n', str(KIT/name)], check=True)


if __name__ == '__main__':
    unittest.main()
