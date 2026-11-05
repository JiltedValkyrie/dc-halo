"""Gateway counter report: layer hints and unreadable rows."""
import importlib.util
import json
from pathlib import Path
import unittest

path = Path(__file__).resolve().parents[1] / 'tools/net/gateway_report.py'
spec = importlib.util.spec_from_file_location('gateway_report', path)
gateway_report = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gateway_report)


def row(**change):
    base = dict(schema=1, lease=1, role='host', connections=1, connected_ms=1000, close_reason='client_close',
                to_gateway_frames=5, to_browser_frames=5, heartbeat_pings=2, heartbeat_pongs=2,
                helper=dict(accepted=5, dropped=0, failed=0))
    base.update(change)
    return base


class GatewayReport(unittest.TestCase):
    def test_layer_hints(self):
        for change, expected in (({}, 'transport_carried_traffic_look_at_game'),
                                 (dict(connections=0), 'browser_never_connected'),
                                 (dict(close_reason='client_disconnect'), 'transport_lost'),
                                 (dict(to_gateway_frames=0), 'guest_sent_nothing'),
                                 (dict(to_browser_frames=0), 'no_reply_traffic'),
                                 (dict(heartbeat_pongs=0), 'transport_not_answering'),
                                 (dict(helper=dict(accepted=5, dropped=0, failed=1)), 'gateway_helper_failed'),
                                 (dict(helper=dict(accepted=0, dropped=0, failed=0)), 'gateway_refused_all_guest_traffic'),
                                 (dict(helper=dict(accepted=5, dropped=3, failed=0)), 'gateway_dropped_replies')):
            self.assertEqual(gateway_report.verdict(row(**change)), expected, change)

    def test_report_keeps_only_known_fields(self):
        result = gateway_report.report([json.dumps(row(address='must not pass')), 'junk'])
        self.assertEqual(result['unreadable_rows'], 1)
        self.assertNotIn('address', result['leases'][0])
        self.assertEqual(result['acceptance'], 'UNQUALIFIED')


if __name__ == '__main__':
    unittest.main()
