"""Portable UI smoke test with temporary user state; no device writes."""
from pathlib import Path
import sys
import tempfile
import tkinter as tk
import unittest
from unittest.mock import patch
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import app

class GuiTests(unittest.TestCase):
    def test_image_and_gif_selection_and_cancel(self):
        with tempfile.TemporaryDirectory() as temp,patch.object(app,'data_dir',return_value=Path(temp)):
            root=tk.Tk();root.withdraw()
            ui=app.App(root)
            image=Path(temp)/'foto com espaços.png';Image.new('RGB',(600,300),'green').save(image)
            gif=Path(temp)/'animação.gif'
            Image.new('RGB',(400,200),'red').save(gif,save_all=True,append_images=[Image.new('RGB',(400,200),'blue')],duration=150,loop=0)
            with patch.object(app.filedialog,'askopenfilename',return_value=str(image)):
                for slot in (1,2,3):
                    ui.choose_image(slot)
                    with Image.open(Path(temp)/f'minitela/images/img{slot}.jpg') as saved:self.assertEqual(saved.size,(215,215))
            with patch.object(app.filedialog,'askopenfilename',return_value=str(gif)):ui.choose_gif()
            self.assertEqual(len(ui.frames),2);self.assertTrue(ui.gif.exists())
            previous=ui.gif.read_bytes()
            with patch.object(app.filedialog,'askopenfilename',return_value=''):ui.choose_gif();ui.choose_image(1)
            self.assertEqual(ui.gif.read_bytes(),previous)
            ui.animate();root.update();self.assertFalse(ui.busy)
            ui.quit()

if __name__=='__main__':unittest.main()
