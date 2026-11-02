"""Portable MiniTela media UI. Vendor assets are configured separately."""
import json
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from PIL import Image, ImageOps, ImageTk
from configure import data_dir

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / 'tools'))
from minitela_ctl import Minitela, find_port, app_running
from acf_codec import verify_checksum


class App:
    def __init__(self, root):
        self.root = root
        self.data = data_dir()
        self.media = self.data / 'minitela-images'
        self.media.mkdir(parents=True, exist_ok=True)
        self.queue = queue.Queue()
        self.busy = False
        self.frames = []
        self.frame_index = 0
        self.gif = self.media / 'selected.gif'
        root.title('MiniTela — Imagens e GIFs')
        root.geometry('780x590')
        root.minsize(600, 450)
        root.protocol('WM_DELETE_WINDOW', root.iconify)
        tabs = ttk.Notebook(root)
        tabs.pack(fill='both', expand=True, padx=12, pady=12)
        images, gifs = ttk.Frame(tabs), ttk.Frame(tabs)
        tabs.add(images, text='Imagens'); tabs.add(gifs, text='GIFs')
        ttk.Label(images, text='Selecione suas fotos do computador para as três posições.').pack(pady=8)
        self.photos = []
        row = ttk.Frame(images); row.pack()
        for slot in (1, 2, 3):
            column = ttk.Frame(row); column.pack(side='left', padx=8)
            label = ttk.Label(column, text=f'Imagem {slot}'); label.pack()
            self.photos.append(label)
            ttk.Button(column, text=f'Escolher imagem {slot}…', command=lambda i=slot:self.choose_image(i)).pack(pady=8)
            self.refresh_image(slot)
        ttk.Button(images, text='Preparar e enviar imagens', command=lambda:self.prepare(False)).pack(pady=10)
        ttk.Label(gifs, text='Selecione um GIF animado do computador. Até 5 segundos a 6 quadros/s.').pack(pady=8)
        ttk.Button(gifs, text='Escolher GIF do computador…', command=self.choose_gif).pack()
        self.preview = ttk.Label(gifs, text='Nenhum GIF selecionado'); self.preview.pack(pady=8)
        ttk.Button(gifs, text='Preparar e enviar GIF', command=lambda:self.prepare(True)).pack()
        ttk.Label(gifs, text='O GIF ocupa a primeira posição de Imagens na tela física; posições 2 e 3 são preservadas.').pack(pady=8)
        self.status = tk.StringVar(value='Fechar ou minimizar mantém o aplicativo na barra de tarefas.')
        ttk.Label(root, textvariable=self.status, wraplength=740).pack(padx=12, pady=8)
        ttk.Button(root, text='Encerrar aplicativo', command=self.quit).pack(pady=6)
        if self.gif.exists():
            try:self.load_gif(self.gif)
            except Exception as error:self.status.set(str(error))
        root.after(100, self.tick)

    def refresh_image(self, slot):
        path = self.data / f'minitela/images/img{slot}.jpg'
        if path.exists():
            with Image.open(path) as image:
                photo = ImageTk.PhotoImage(ImageOps.pad(image.convert('RGB'), (150, 150), color='white'))
            self.photos[slot-1].configure(image=photo)
            self.photos[slot-1].image = photo

    def choose_image(self, slot):
        if self.busy:return
        name = filedialog.askopenfilename(parent=self.root, title=f'Escolher imagem {slot}',
                 filetypes=[('Imagens', '*.png *.jpg *.jpeg *.bmp *.webp'), ('Todos os arquivos', '*')])
        if not name:return
        try:
            with Image.open(name) as image:
                output = ImageOps.pad(ImageOps.exif_transpose(image).convert('RGB'), (215, 215), color='white')
                target = self.data / f'minitela/images/img{slot}.jpg'
                target.parent.mkdir(parents=True, exist_ok=True)
                temporary = target.with_suffix('.tmp')
                output.save(temporary, 'JPEG', quality=90); temporary.replace(target)
            self.refresh_image(slot)
            self.status.set('Imagem selecionada. Clique em Preparar e enviar imagens para aplicar.')
        except Exception as error:messagebox.showerror('Não foi possível abrir a imagem', str(error))

    def load_gif(self, name):
        if Path(name).stat().st_size > 50*1024*1024:raise ValueError('Escolha um GIF de até 50 MB.')
        frames = []
        with Image.open(name) as image:
            if image.format != 'GIF' or getattr(image, 'n_frames', 1) < 2:raise ValueError('Escolha um GIF animado.')
            elapsed = 0
            for index in range(min(image.n_frames, 300)):
                image.seek(index)
                duration = max(20, image.info.get('duration', 100))
                frames.append((ImageTk.PhotoImage(ImageOps.pad(image.convert('RGB'), (240, 240), color='white')), duration))
                elapsed += duration
                if elapsed >= 5000:break
        self.frames = frames; self.frame_index = 0

    def choose_gif(self):
        if self.busy:return
        name = filedialog.askopenfilename(parent=self.root, title='Escolher GIF animado', filetypes=[('GIF animado', '*.gif')])
        if not name:return
        try:
            self.load_gif(name)
            temporary = self.gif.with_suffix('.tmp'); shutil.copyfile(name, temporary); temporary.replace(self.gif)
            self.status.set('Confira a animação e clique em Preparar e enviar GIF para aplicar.')
        except Exception as error:messagebox.showerror('Não foi possível abrir o GIF', str(error))

    def prepare(self, animated):
        if self.busy:return
        if not (self.media/'settings.json').exists():
            messagebox.showerror('Configuração necessária', 'Execute configure.py com os recursos e o IDE do fabricante. Consulte o README.');return
        if animated and not self.gif.exists():messagebox.showerror('GIF ausente', 'Escolha um GIF primeiro.');return
        if app_running():messagebox.showerror('MiniTela em uso', 'Encerre o aplicativo original antes de usar este aplicativo.');return
        self.busy=True; self.status.set('Preparando os arquivos… Aguarde; a interface continua disponível.')
        def work():
            try:
                command=[sys.executable,str(ROOT/'compile-images.py')]
                if animated:command+=['--gif',str(self.gif)]
                result=subprocess.run(command,capture_output=True,text=True,timeout=240)
                if result.returncode:raise RuntimeError(result.stderr[-2500:] or result.stdout[-2500:])
                data=(self.media/'Texture.acf').read_bytes()
                if len(data)>4*1024*1024 or not verify_checksum(data):raise ValueError('Textura inválida; envio cancelado.')
                port=find_port()
                if not port:raise RuntimeError('MiniTela USB 0324:0324 não encontrada. Verifique conexão e permissões.')
                device=Minitela(port)
                try:device.upload(data,progress=lambda p:self.queue.put(('status',f'Enviando: {p}%')))
                finally:device.close()
                self.queue.put(('done','Transferência concluída. Na MiniTela física, selecione Imagens.'))
            except Exception as error:self.queue.put(('error',str(error)))
        threading.Thread(target=work,daemon=True).start()

    def tick(self):
        while not self.queue.empty():
            kind,message=self.queue.get()
            self.status.set(message)
            if kind in ('done','error'):self.busy=False
            if kind=='error':messagebox.showerror('Não foi possível concluir',message)
        self.root.after(100,self.tick)

    def animate(self):
        duration=100
        if self.frames:
            frame,duration=self.frames[self.frame_index%len(self.frames)]
            self.preview.configure(image=frame,text='')
            self.frame_index+=1
        self.root.after(duration,self.animate)

    def quit(self):
        if self.busy:messagebox.showinfo('Operação em andamento','Aguarde a preparação ou transferência terminar.');return
        self.root.destroy()


if __name__ == '__main__':
    root=tk.Tk();app=App(root);app.animate()
    if '--background' in sys.argv:root.after(100,root.iconify)
    root.mainloop()
