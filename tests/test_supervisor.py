import unittest
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"linux"))
from unittest.mock import MagicMock
from supervisor import Supervisor

class Tests(unittest.TestCase):
    def setUp(self):
        self.now=0;self.device=('ttyACM5',1,2)
        self.children=[]
        def launch():
            child=MagicMock();child.poll.return_value=None;self.children.append(child);return child
        self.worker=Supervisor(launch,lambda:self.device,lambda:self.now)
        self.worker.tick();self.now=2;self.worker.tick()
        self.assertEqual(len(self.children),1)
    def test_suspend_resume(self):
        self.worker.sleep_changed(True);self.children[0].terminate.assert_called_once()
        self.now=100;self.worker.tick();self.assertEqual(len(self.children),1)
        self.worker.sleep_changed(False);self.worker.tick();self.now=103;self.worker.tick()
        self.assertEqual(len(self.children),2)
    def test_usb_renumber(self):
        self.device=None;self.worker.tick();self.children[0].terminate.assert_called_once()
        self.now=100;self.worker.tick();self.assertEqual(len(self.children),1)
        self.device=('ttyACM6',2,2);self.worker.tick();self.now=103;self.worker.tick()
        self.assertEqual(len(self.children),2)
    def test_process_exit(self):
        self.children[0].poll.return_value=1;self.worker.tick();self.now=5;self.worker.tick()
        self.assertEqual(len(self.children),2)
    def test_shutdown_does_not_restart(self):
        self.worker.close();self.assertFalse(self.worker.tick());self.assertEqual(len(self.children),1)

if __name__ == '__main__':unittest.main()
