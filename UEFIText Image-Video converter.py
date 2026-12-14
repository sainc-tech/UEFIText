#!/usr/bin/env python3
# UEFIText Asset Converter (Final Tkinter Edition)
# Dependencies: pip install Pillow numpy
# System: sudo apt install ffmpeg

import sys, os, struct, subprocess, shutil, threading
from pathlib import Path
import tkinter as tk
from tkinter import ttk, filedialog

try:
    import numpy as np
    from PIL import Image
except ImportError:
    print("Pillow/numpy missing. Run: pip install Pillow numpy")
    sys.exit(1)

# --- Format Constants (Matches UEFIText Main.c exactly) ---
def bap_header(magic, w, h, fps, frames):
    return struct.pack('<4sHHHHI', magic, w, h, fps, 0, frames)

def rgb565_raw_header(w, h):
    return struct.pack('<HH', w, h) + b'\x00\x00\x00\x00'

def textimg_header(w, h):
    return struct.pack('<4sHHHHI', b'TEXT', w, h, 0, 0, 1)

def rgb_to_565(arr):
    r = (arr[..., 0] >> 3).astype(np.uint16)
    g = (arr[..., 1] >> 2).astype(np.uint16)
    b = (arr[..., 2] >> 3).astype(np.uint16)
    v = (r << 11) | (g << 5) | b
    return v.astype('<u2').tobytes()

def rgb_to_bap1(arr, threshold):
    luma = (0.299*arr[...,0] + 0.587*arr[...,1] + 0.114*arr[...,2])
    bits = (luma > threshold).astype(np.uint8)
    return np.packbits(bits, axis=1).tobytes()

def probe_video(path):
    cmd = ["ffprobe", "-v", "error", "-select_streams", "v:0",
           "-show_entries", "stream=width,height,r_frame_rate",
           "-show_entries", "format=duration", "-of", "default=noprint_wrappers=1", path]
    out = subprocess.run(cmd, capture_output=True, text=True).stdout
    info = {k: v for line in out.splitlines() if '=' in line for k, v in [line.split('=', 1)]}
    w, h = int(info.get('width', 0)), int(info.get('height', 0))
    dur = float(info.get('duration', 0.0))
    num, den = (info.get('r_frame_rate', '30/1').split('/') + ['1'])[:2]
    fps = float(num) / float(den) if float(den) else 30.0
    return w, h, fps, dur

class App:
    def __init__(self, root):
        self.root = root
        self.root.title("UEFIText image+video converter")

        # Initial size, fully resizable
        self.root.geometry("850x900")
        self.root.minsize(650, 600)

         # Save to the same folder where this Python script is located
        self.outdir = str(Path(__file__).parent.resolve())

        # Sleek solid dark theme (Catppuccin Mocha style)
        style = ttk.Style()
        style.theme_use('clam')
        style.configure("TFrame", background="#1e1e2e")
        style.configure("TLabel", background="#1e1e2e", foreground="#cdd6f4", font=("Segoe UI", 10))
        style.configure("Title.TLabel", font=("Segoe UI", 18, "bold"), foreground="#89b4fa")
        style.configure("Card.TLabelframe", background="#1e1e2e", borderwidth=2)
        style.configure("Card.TLabelframe.Label", background="#1e1e2e", foreground="#89b4fa", font=("Segoe UI", 11, "bold"))
        style.configure("TButton", font=("Segoe UI", 10), padding=6)
        style.configure("Accent.TButton", background="#89b4fa", foreground="#1e1e2e", font=("Segoe UI", 10, "bold"))
        style.map("Accent.TButton", background=[('active', '#74c7ec')])

        self.build_ui()
        self.log("System ready. ffmpeg/ffprobe: " + ("Found" if shutil.which("ffmpeg") else "MISSING"))

    def log(self, msg):
        self.log_text.configure(state='normal')
        self.log_text.insert(tk.END, msg + "\n")
        self.log_text.see(tk.END)
        self.log_text.configure(state='disabled')

    def build_ui(self):
        # Main container
        main_frame = ttk.Frame(self.root)
        main_frame.pack(fill='both', expand=True, padx=20, pady=20)

        # Title
        ttk.Label(main_frame, text="UEFIText Converter", style="Title.TLabel").pack(pady=(0, 15))

        # Output Dir
        dir_frame = ttk.Frame(main_frame)
        dir_frame.pack(fill='x', pady=10)
        ttk.Label(dir_frame, text="Save to:").pack(side='left', padx=(0, 10))
        self.out_entry = ttk.Entry(dir_frame)
        self.out_entry.insert(0, self.outdir)
        self.out_entry.pack(side='left', fill='x', expand=True, padx=(0, 10))
        ttk.Button(dir_frame, text="Browse", command=self.browse_out).pack(side='right')

        # --- VIDEO SECTION ---
        vid_frame = ttk.LabelFrame(main_frame, text="Video -> BAP + WAV", style="Card.TLabelframe", padding=15)
        vid_frame.pack(fill='x', pady=10)

        v1 = ttk.Frame(vid_frame)
        v1.pack(fill='x', pady=5)
        self.vid_entry = ttk.Entry(v1)
        self.vid_entry.pack(side='left', fill='x', expand=True, padx=(0, 10))
        ttk.Button(v1, text="Browse Video", command=self.browse_video).pack(side='right')

        v2 = ttk.Frame(vid_frame)
        v2.pack(fill='x', pady=10)
        v2.grid_columnconfigure(1, weight=1)
        v2.grid_columnconfigure(3, weight=1)

        ttk.Label(v2, text="Width:").grid(row=0, column=0, sticky='w', padx=5)
        self.vid_w = ttk.Spinbox(v2, from_=1, to=320, width=8); self.vid_w.set(320); self.vid_w.grid(row=0, column=1, sticky='ew', padx=5)

        ttk.Label(v2, text="Height:").grid(row=0, column=2, sticky='w', padx=5)
        self.vid_h = ttk.Spinbox(v2, from_=1, to=180, width=8); self.vid_h.set(180); self.vid_h.grid(row=0, column=3, sticky='ew', padx=5)

        ttk.Label(v2, text="FPS:").grid(row=1, column=0, sticky='w', padx=5, pady=(5,0))
        self.vid_fps = ttk.Spinbox(v2, from_=1, to=60, width=8); self.vid_fps.set(30); self.vid_fps.grid(row=1, column=1, sticky='ew', padx=5, pady=(5,0))

        ttk.Label(v2, text="Mode:").grid(row=1, column=2, sticky='w', padx=5, pady=(5,0))
        self.vid_mode = ttk.Combobox(v2, values=["BAP1 (Mono)", "BAP2 (Color)"], state="readonly", width=15)
        self.vid_mode.set("BAP2 (Color)"); self.vid_mode.grid(row=1, column=3, sticky='ew', padx=5, pady=(5,0))

        v3 = ttk.Frame(vid_frame)
        v3.pack(fill='x', pady=10)
        ttk.Label(v3, text="BAP Name:").pack(side='left', padx=(0, 5))
        self.vid_bap = ttk.Entry(v3); self.vid_bap.insert(0, "BadApple.bap"); self.vid_bap.pack(side='left', fill='x', expand=True, padx=(0, 15))
        ttk.Label(v3, text="WAV Name:").pack(side='left', padx=(0, 5))
        self.vid_wav = ttk.Entry(v3); self.vid_wav.insert(0, "BadApple.wav"); self.vid_wav.pack(side='left', fill='x', expand=True)

        self.vid_btn = ttk.Button(vid_frame, text="Convert Video", style="Accent.TButton", command=self.start_video)
        self.vid_btn.pack(pady=(10, 0), ipadx=20, ipady=5)

        # --- IMAGE SECTION ---
        img_frame = ttk.LabelFrame(main_frame, text="Image -> RGB565 / .textimg", style="Card.TLabelframe", padding=15)
        img_frame.pack(fill='x', pady=10)

        i1 = ttk.Frame(img_frame)
        i1.pack(fill='x', pady=5)
        self.img_entry = ttk.Entry(i1)
        self.img_entry.pack(side='left', fill='x', expand=True, padx=(0, 10))
        ttk.Button(i1, text="Browse Image", command=self.browse_image).pack(side='right')

        i2 = ttk.Frame(img_frame)
        i2.pack(fill='x', pady=10)
        i2.grid_columnconfigure(1, weight=1)
        i2.grid_columnconfigure(3, weight=1)

        ttk.Label(i2, text="Format:").grid(row=0, column=0, sticky='w', padx=5)
        self.img_fmt = ttk.Combobox(i2, values=["textimg", "RGB565 raw", "Both"], state="readonly", width=15)
        self.img_fmt.set("textimg"); self.img_fmt.grid(row=0, column=1, sticky='ew', padx=5)

        ttk.Label(i2, text="Base Name:").grid(row=0, column=2, sticky='w', padx=5)
        self.img_base = ttk.Entry(i2); self.img_base.insert(0, "wallpaper"); self.img_base.grid(row=0, column=3, sticky='ew', padx=5)

        self.img_btn = ttk.Button(img_frame, text="Convert Image", style="Accent.TButton", command=self.start_image)
        self.img_btn.pack(pady=(10, 0), ipadx=20, ipady=5)

        # --- LOG SECTION ---
        log_frame = ttk.LabelFrame(main_frame, text="Log Output", style="Card.TLabelframe", padding=10)
        log_frame.pack(fill='both', expand=True, pady=(10, 0))

        self.log_text = tk.Text(log_frame, bg="#11111b", fg="#a6e3a1", font=("Consolas", 10), state='disabled', wrap='word')
        self.log_text.pack(fill='both', expand=True)

    def browse_out(self):
        d = filedialog.askdirectory(initialdir=self.outdir)
        if d: self.outdir = d; self.out_entry.delete(0, tk.END); self.out_entry.insert(0, d)

    def browse_video(self):
        f = filedialog.askopenfilename(filetypes=[("Videos", "*.mp4 *.mkv *.mov *.avi *.webm")])
        if f:
            self.vid_entry.delete(0, tk.END); self.vid_entry.insert(0, f)
            w, h, fps, dur = probe_video(f)
            self.log(f"Probed: {os.path.basename(f)} ({w}x{h} @ {fps:.2f}fps)")

    def browse_image(self):
        f = filedialog.askopenfilename(filetypes=[("Images", "*.png *.jpg *.jpeg *.bmp *.gif")])
        if f: self.img_entry.delete(0, tk.END); self.img_entry.insert(0, f)

    def start_video(self):
        src = self.vid_entry.get().strip()
        if not src or not os.path.isfile(src):
            self.log("Error: Pick a valid video file."); return

        mode = 'color' if 'Color' in self.vid_mode.get() else 'mono'
        self.vid_btn.configure(state='disabled')
        self.log("Starting video conversion...")

        threading.Thread(target=self.run_video, args=(src, mode), daemon=True).start()

    def run_video(self, src, mode):
        try:
            # FIX 1: Cast Spinbox strings to integers
            w = int(self.vid_w.get())
            h = int(self.vid_h.get())
            fps = int(self.vid_fps.get())

            bap_name = self.vid_bap.get() or "out.bap"
            wav_name = self.vid_wav.get() or "out.wav"

            # Convert Audio
            wav_path = os.path.join(self.outdir, wav_name)
            wav_cmd = ["ffmpeg", "-nostdin", "-y", "-i", src, "-vn", "-ac", "2", "-ar", "48000", "-acodec", "pcm_s16le", wav_path]
            wav_proc = subprocess.run(wav_cmd, capture_output=True, text=True)
            if wav_proc.returncode != 0:
                raise Exception(f"WAV conversion failed: {wav_proc.stderr.strip()}")

            # Convert Video
            magic = b'BAP2' if mode == 'color' else b'BAP1'
            bap_path = os.path.join(self.outdir, bap_name)
            frame_rgb = w * h * 3
            vcmd = ["ffmpeg", "-nostdin", "-y", "-i", src, "-vf", f"scale={w}:{h}:flags=bilinear,fps={fps}", "-pix_fmt", "rgb24", "-f", "rawvideo", "-"]
            proc = subprocess.Popen(vcmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)

            count = 0
            with open(bap_path, 'wb') as f:
                f.write(bap_header(magic, w, h, fps, 0))
                while True:
                    raw = proc.stdout.read(frame_rgb)
                    if len(raw) < frame_rgb:
                        break
                    arr = np.frombuffer(raw, np.uint8).reshape(h, w, 3)
                    f.write(rgb_to_565(arr) if mode == 'color' else rgb_to_bap1(arr, 110))
                    count += 1

                    # FIX 2: Progress logging every 500 frames
                    if count % 500 == 0:
                        self.root.after(0, lambda c=count: self.log(f"Processing... {c} frames done"))

            proc.stdout.close()
            proc.wait()

            stderr_output = proc.stderr.read().decode('utf-8', errors='ignore').strip()
            if proc.returncode != 0 and count == 0:
                raise Exception(f"BAP conversion failed: {stderr_output}")

            # Patch the frame count in the header
            with open(bap_path, 'r+b') as f:
                f.seek(12)
                f.write(struct.pack('<I', count))

            self.root.after(0, lambda: self.log(f"Video done: {count} frames -> {bap_name} + {wav_name}"))
        except Exception as e:
            error_msg = str(e)
            self.root.after(0, lambda: self.log(f"Video error: {error_msg}"))
        finally:
            self.root.after(0, lambda: self.vid_btn.configure(state='normal'))

    def start_image(self):
        src = self.img_entry.get().strip()
        if not src or not os.path.isfile(src):
            self.log("Error: Pick a valid image file."); return

        self.img_btn.configure(state='disabled')
        threading.Thread(target=self.run_image, args=(src,), daemon=True).start()

    def run_image(self, src):
        try:
            img = Image.open(src).convert('RGB')
            arr = np.array(img, np.uint8)
            data = rgb_to_565(arr)
            fmt = self.img_fmt.get()
            base = self.img_base.get() or "out"
            made = []

            if fmt in ('RGB565 raw', 'Both'):
                p = os.path.join(self.outdir, base + '.rgb565')
                with open(p, 'wb') as f: f.write(rgb565_raw_header(img.width, img.height)); f.write(data)
                made.append(os.path.basename(p))
            if fmt in ('textimg', 'Both'):
                p = os.path.join(self.outdir, base + '.textimg')
                with open(p, 'wb') as f: f.write(textimg_header(img.width, img.height)); f.write(data)
                made.append(os.path.basename(p))

            self.root.after(0, lambda: self.log(f"Image done: {img.size} -> " + ", ".join(made)))
        except Exception as e:
            self.root.after(0, lambda: self.log(f"Image error: {e}"))
        finally:
            self.root.after(0, lambda: self.img_btn.configure(state='normal'))

if __name__ == "__main__":
    root = tk.Tk()
    App(root)
    root.mainloop()
