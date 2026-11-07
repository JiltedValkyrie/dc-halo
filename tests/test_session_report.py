"""A paired report must not promote sparse or mismatched logs to acceptance."""
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('session_report', Path(__file__).resolve().parents[1] / 'tools/net/session_report.py')
report = importlib.util.module_from_spec(spec)
spec.loader.exec_module(report)


class SessionReport(unittest.TestCase):
    def test_empty_and_identical_are_incomplete(self):
        for blob in (b'', b'NET A join: in session with fixture\n'):
            result = report.paired_report(blob, blob)
            self.assertTrue(result['identical_logs'])
            self.assertEqual(result['evidence'], 'incomplete_or_mismatched')

    def test_join_does_not_certify_gameplay(self):
        result = report.paired_report(b'NET A join: in session with guest\n', b'NET B join: in session with host\n')
        self.assertEqual(result['evidence'], 'both_roles_report_join')
        self.assertEqual(result['acceptance'], 'UNQUALIFIED')

    def test_swapped_roles_and_refusal(self):
        result = report.paired_report(b'NET B join: in session with host\n', b'NET A join: refused, reason 3\n')
        self.assertEqual(result['evidence'], 'incomplete_or_mismatched')
        self.assertTrue(all(p['role_mismatch'] for p in result['peers']))

    def test_timing_is_local_and_audio_gap_preserved(self):
        data = (b'NET A ms=4294967290 rtt=42 q=1 txB/s 100 rxB/s 90 pkts 7 lost 2 late 1 dup 0 drop 3\r\n'
                b'MUSIC music underrun: poll gap 555 ms, the stream rides out 371 ms (possibly)\n'
                b'MPDATA done phase=map error=0 checks=50 elapsed_ms=600\n')
        peer = report.summarize(data, 'host')
        self.assertEqual(peer['traffic_samples'][0]['guest_ms'], 4294967290)
        self.assertEqual(peer['traffic_samples'][0]['drop'], 3)
        self.assertEqual(peer['max_music_poll_gap_ms'], 555)
        self.assertEqual(peer['audio_underruns'][0]['buffer_allowance_ms'], 371)
        self.assertEqual(peer['data_phases'][0]['line'], 3)

    def test_truncated_samples_not_invented(self):
        peer = report.summarize(b'NET A ms=5 rtt=\xff\nNET A join: no answer from fixture\n', 'host')
        self.assertEqual(peer['traffic_samples'], [])
        self.assertEqual(peer['join_events'], 0)
        self.assertEqual(peer['max_music_poll_gap_ms'], None)


if __name__ == '__main__':
    unittest.main()
