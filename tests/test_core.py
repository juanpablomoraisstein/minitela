import importlib.util
from pathlib import Path
import struct
import sys
import tempfile
import types
import unittest
from unittest.mock import patch, MagicMock

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT));sys.path.insert(0,str(ROOT/'tools'))
import minitela_ctl as ctl
import acf_codec as codec
import configure


class CoreTests(unittest.TestCase):
    def test_fragmented_usb_frames(self):
        frame=ctl.build_frame(0x0090,b'hello\x00')
        for split in range(1,len(frame)):
            buf=bytearray(frame[:split]);self.assertEqual(ctl.parse_frames(buf),[])
            buf.extend(frame[split:]);self.assertEqual(ctl.parse_frames(buf),[(0x0090,b'hello\x00')]);self.assertEqual(buf,b'')

    def test_frame_resynchronizes(self):
        buf=bytearray(b'noise'+ctl.build_frame(0x90,b'bad')[:-2]+b'XX'+ctl.build_frame(0x80))
        self.assertEqual(ctl.parse_frames(buf),[(0x80,b'')])

    def test_checksum_detects_corruption(self):
        data=bytearray(struct.pack('<IIII',8,0,123,codec.FOOTER_MAGIC))
        codec.set_checksum(data);self.assertTrue(codec.verify_checksum(data))
        data[8]^=1;self.assertFalse(codec.verify_checksum(data))

    def test_serial_handles_split_reads(self):
        port=MagicMock();frame=ctl.build_frame(0x80,b'answer')
        port.read.side_effect=[frame[:4],frame[4:]];port.in_waiting=64
        with patch.dict(sys.modules,{'serial':types.SimpleNamespace(Serial=MagicMock(return_value=port))}):
            transport=ctl.RawSerial('COM7');self.assertEqual(transport.poll(),[])
            self.assertEqual(transport.poll(),[(0x80,b'answer')]);transport.close();port.close.assert_called_once()

    def test_discovery_rejects_ambiguous_devices(self):
        from serial.tools import list_ports
        entries=[types.SimpleNamespace(device='COM7',vid=0x0324,pid=0x0324),types.SimpleNamespace(device='COM8',vid=0x0324,pid=0x0324)]
        with patch.object(list_ports,'comports',return_value=entries):
            with self.assertRaises(RuntimeError):ctl.find_port()
        with patch.object(list_ports,'comports',return_value=entries[:1]):self.assertEqual(ctl.find_port(),'COM7')

    def test_missing_vendor_files_preserve_settings(self):
        with tempfile.TemporaryDirectory() as temp,patch.object(configure,'data_dir',return_value=Path(temp)):
            settings=Path(temp)/'minitela-images/settings.json';settings.parent.mkdir();settings.write_text('{"old":true}')
            with self.assertRaises(ValueError):configure.configure(temp,temp)
            self.assertEqual(settings.read_text(),'{"old":true}')

    def test_upload_rejects_bad_page_size(self):
        device=ctl.Minitela.__new__(ctl.Minitela);device.verbose=False
        device.handshake=lambda:1024
        device.download_status=lambda:{'status':0x10,'file_id':'','offset':0}
        device.request=lambda *a,**kw:struct.pack('>II',0,0)
        with self.assertRaisesRegex(RuntimeError,'página'):device.upload(b'test')


if __name__=='__main__':unittest.main()
