import hashlib
import unittest
from host.fwtool import Client, ProtocolError
from host.model import Device, Transport
IMAGE=b'\xe9MODEL:'+bytes(range(256))*8

class RecoveryTests(unittest.TestCase):
    def make(self):
        d=Device();return d,Client(Transport(d), timeout=.05)
    def test_update_confirm(self):
        d,c=self.make();r=c.update(IMAGE)
        self.assertEqual(r['result'],'selected_for_trial_boot');self.assertTrue(d.pending)
        d.advance(15000);self.assertTrue(d.ready);self.assertEqual(d.running,1)
        d.boot();self.assertEqual(d.running,1)
    def test_all_interrupted_chunk_boundaries(self):
        for offset in range(0,len(IMAGE),256):
            with self.subTest(offset=offset):
                d,c=self.make();c.update(IMAGE,interrupt_after=offset)
                d.advance(15000);self.assertIsNone(d.buffer);self.assertEqual(d.selected,0)
                d.boot();self.assertEqual(d.running,0);self.assertEqual(d.slots[0],b'known-good')
    def test_corruption_first_middle_last(self):
        for offset in (0,len(IMAGE)//2,len(IMAGE)-1):
            d,c=self.make()
            with self.assertRaises(ProtocolError): c.update(IMAGE,corrupt_offset=offset)
            self.assertEqual(d.selected,0)
    def test_valid_hash_invalid_image(self):
        d,c=self.make()
        with self.assertRaises(ProtocolError): c.update(b'invalid-native-image')
        self.assertEqual(d.selected,0)
    def test_power_loss_trial_boot_rolls_back(self):
        d,c=self.make();c.update(IMAGE);d.boot()
        self.assertEqual(d.running,0);self.assertFalse(d.valid[1])
    def test_each_stalled_task_rolls_back(self):
        for task in range(3):
            d,c=self.make();c.update(IMAGE);d.advance(10001,stalled=task)
            self.assertEqual(d.running,0);self.assertIn(('stall',task),d.logs)
    def test_outages_and_sensor_failure_do_not_block_confirmation(self):
        d,c=self.make();c.update(IMAGE);d.weather_available=False;d.sensor_available=False
        d.advance(15000);self.assertTrue(d.ready);self.assertEqual(d.running,1)
    def test_unhealthy_device_rejects_update(self):
        d,c=self.make();d.ready=False
        with self.assertRaises(ProtocolError): c.update(IMAGE)
        self.assertIsNone(d.buffer)
    def test_duplicate_chunk_aborts(self):
        d,c=self.make();c.command(f'BEGIN {len(IMAGE)} {hashlib.sha256(IMAGE).hexdigest()}')
        c.command('DATA 0 '+IMAGE[:256].hex())
        with self.assertRaises(ProtocolError): c.command('DATA 0 '+IMAGE[:256].hex())
        self.assertIsNone(d.buffer);self.assertEqual(d.selected,0)
    def test_missing_ack_is_bounded(self):
        class Quiet:
            def write(self,data): pass
            def readline(self): return b''
        with self.assertRaises(TimeoutError): Client(Quiet(),timeout=.001).command('STATUS')
    def test_slot_alternation_preserves_last_confirmed(self):
        d,c=self.make();c.update(IMAGE);d.advance(15000)
        c.update(IMAGE+b'v2');d.boot()
        self.assertEqual(d.running,1);self.assertEqual(d.slots[1],IMAGE)
if __name__=='__main__': unittest.main(verbosity=2)
