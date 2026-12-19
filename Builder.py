"""Optional Windows interface. PowerShell owns validation, compilation and signing."""
from __future__ import annotations
import json
import os
from pathlib import Path
import queue
import subprocess
import threading
import tkinter as tk
from tkinter import ttk, messagebox
from tkinter.scrolledtext import ScrolledText

ROOT = Path(__file__).resolve().parent
PS = Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32/WindowsPowerShell/v1.0/powershell.exe"
NAVY, MUTED, VIOLET, PALE = "#101d30", "#586677", "#6535aa", "#f2f4f8"


def command(name=None, whole=False, offline=False):
    args = [str(PS), "-NoLogo", "-NoProfile", "-NonInteractive", "-ExecutionPolicy",
            "Bypass", "-File", str(ROOT / "Build.ps1"), "-FromGUI"]
    env = os.environ.copy()
    env.pop("URBZ_SELECTED_DISC", None)
    if name is None:
        args.append("-ScanJson")
    else:
        env["URBZ_SELECTED_DISC"] = name
        if whole:
            args.append("-WholeDisc")
        if offline:
            args.append("-Offline")
    return args, env


def worker(events, name, whole, offline):
    """Run without a shell. The Tk thread is the only writer to the window."""
    args, env = command(name, whole, offline)
    try:
        with subprocess.Popen(args, cwd=ROOT, env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                              errors="replace", creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)) as child:
            if name is None:
                data = child.stdout.read().lstrip("\ufeff")
                if child.wait():
                    raise RuntimeError(data)
                rows = json.loads(data)
                if not isinstance(rows, list):
                    raise ValueError("Unexpected scanner result")
                events.put(("rows", rows))
            else:
                for line in child.stdout:
                    events.put(("log", line))
                if child.wait():
                    raise RuntimeError("Build stopped. Check the last messages above.")
                events.put(("success", "Build complete. Open Output for your private APPX."))
    except Exception as exc:
        events.put(("error", str(exc)))


class Builder:
    def __init__(self, root):
        self.root = root
        self.busy = False
        self.rows = {}
        self.events = queue.Queue()
        root.title("Urbz Revisited  |  Local builder")
        root.configure(bg=PALE)
        root.minsize(735, 545)
        root.geometry("865x650")
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.icon = tk.PhotoImage(file=str(ROOT / "Package/Brand/Small.png"))
        root.iconphoto(True, self.icon)
        style = ttk.Style(root)
        style.theme_use("clam")
        style.configure(".", font=("Segoe UI", 10), background=PALE, foreground=NAVY)
        style.configure("TButton", background="white", padding=(12, 7), borderwidth=1)
        style.map("TButton", background=[("active", "#e4e8f0")])
        style.configure("Primary.TButton", background=VIOLET, foreground="white",
                        font=("Segoe UI", 10, "bold"))
        style.map("Primary.TButton", background=[("disabled", "#dce0e9"), ("active", "#532887")],
                  foreground=[("disabled", "#637188")])
        style.configure("Treeview", rowheight=29, background="white", fieldbackground="white")
        style.map("Treeview", background=[("selected", "#e7dcfb")], foreground=[("selected", NAVY)])
        style.configure("Treeview.Heading", padding=5, font=("Segoe UI", 9, "bold"))
        banner = tk.Frame(root, bg=NAVY)
        banner.pack(fill="x")
        self.tile = tk.PhotoImage(file=str(ROOT / "Package/Brand/Tiny.png"))
        tk.Label(banner, image=self.tile, bg=NAVY, bd=0).pack(side="left", padx=(18, 14), pady=9)
        tk.Label(banner, text="Urbz Revisited", fg="white", bg=NAVY,
                 font=("Segoe UI", 19, "bold")).pack(anchor="w", pady=(15, 0))
        tk.Label(banner, text="Windows x64   /   Xbox Dev Mode      •      Builder 0.9.7",
                 font=("Segoe UI", 10), fg="#c7d3e7", bg=NAVY).pack(anchor="w")
        body = ttk.Frame(root, padding=(18, 13, 18, 12))
        body.pack(fill="both", expand=True)
        body.columnconfigure(0, weight=1)
        body.rowconfigure(1, weight=2)
        body.rowconfigure(5, weight=3)
        top = ttk.Frame(body)
        top.grid(row=0, column=0, sticky="ew", pady=(0, 8))
        ttk.Label(top, text="Game discs", font=("Segoe UI", 12, "bold")).pack(side="left")
        self.rescan = ttk.Button(top, text="Rescan", command=self.scan)
        self.rescan.pack(side="right")
        ttk.Button(top, text="Open GameDisc", command=lambda: self.open_folder("GameDisc")).pack(side="right", padx=8)
        panel = ttk.Frame(body)
        panel.grid(row=1, column=0, sticky="nsew")
        self.table = ttk.Treeview(panel, selectmode="browse", show="headings",
                                  columns=("file", "size", "layout", "status"), height=4)
        for col, label, width in zip(self.table["columns"], ("Image", "Size", "Layout", "Compatibility"),
                                     (230, 84, 110, 300)):
            self.table.heading(col, text=label, anchor="w")
            self.table.column(col, width=width, minwidth=60, stretch=col in ("file", "status"))
        scroll = ttk.Scrollbar(panel, command=self.table.yview)
        self.table.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.table.pack(fill="both", expand=True)
        self.table.bind("<<TreeviewSelect>>", self.selection)
        self.status = tk.StringVar()
        ttk.Label(body, textvariable=self.status, foreground=VIOLET, wraplength=680).grid(
            row=2, column=0, sticky="w", pady=7)
        options = ttk.Frame(body)
        options.grid(row=3, column=0, sticky="ew")
        self.whole, self.offline = tk.BooleanVar(), tk.BooleanVar()
        self.checks = [ttk.Checkbutton(options, text=text, variable=var) for text, var in
                       (("Keep whole disc", self.whole), ("Offline", self.offline))]
        for box in self.checks:
            box.pack(side="left", padx=(0, 14))
        self.build = ttk.Button(options, text="Build APPX", style="Primary.TButton", command=self.start)
        self.build.pack(side="right")
        ttk.Button(options, text="Open Output", command=lambda: self.open_folder("Output")).pack(side="right", padx=8)
        ttk.Label(body, text="Compact keeps movies. First build downloads 7 verified source files from GitHub.",
                  foreground=MUTED, wraplength=680).grid(row=4, column=0, sticky="w", pady=(6, 9))
        self.log = ScrolledText(body, font=("Consolas", 9), bg=NAVY, fg="#deecff", bd=0,
                                wrap="word", padx=10, pady=8, height=6, width=40, state="disabled")
        self.log.grid(row=5, column=0, sticky="nsew")
        ttk.Label(body, text="Graphics   LT + click right stick   •   PC fullscreen   Alt+Enter   •   Skip the slow opening movie for now.",
                  foreground=MUTED, wraplength=690).grid(row=6, column=0, sticky="w", pady=(9, 0))
        self.scan()
        root.after(80, self.poll)

    def open_folder(self, folder):
        try:
            path = ROOT / folder
            path.mkdir(exist_ok=True)
            os.startfile(str(path))
        except OSError as exc:
            messagebox.showerror("Folder unavailable", str(exc))

    def write(self, text):
        self.log.configure(state="normal")
        self.log.insert("end", text)
        if int(self.log.index("end-1c").split(".")[0]) > 1800:
            self.log.delete("1.0", "500.0")
        self.log.see("end")
        self.log.configure(state="disabled")

    def chosen(self):
        return self.rows.get(next(iter(self.table.selection()), ""))

    def selection(self, event=None):
        row = self.chosen()
        if event and row and not self.busy:
            self.status.set(row["Status"])
        self.build.configure(state="normal" if row and row["Compatible"] and not self.busy else "disabled")

    def set_busy(self, busy):
        self.busy = busy
        for widget in [self.rescan, *self.checks]:
            widget.configure(state="disabled" if busy else "normal")
        self.selection()

    def run(self, name=None):
        self.set_busy(True)
        threading.Thread(target=worker, args=(self.events, name, self.whole.get(), self.offline.get()),
                         daemon=True).start()

    def scan(self):
        if self.busy:
            return
        self.rows.clear()
        self.table.delete(*self.table.get_children())
        self.status.set("Checking disc images...")
        self.run()

    def start(self):
        row = self.chosen()
        if self.busy or not row or not row["Compatible"]:
            return
        self.write("\nBuilding " + row["Name"] + "\n")
        self.status.set("Building locally. Keep this window open.")
        self.run(row["Name"])

    def poll(self):
        for _ in range(100):
            try:
                kind, data = self.events.get_nowait()
            except queue.Empty:
                break
            if kind == "log":
                self.write(data)
                if data.startswith("[") and "/6]" in data:
                    self.status.set(data.strip())
                continue
            self.set_busy(False)
            if kind == "rows":
                for row in data:
                    item = self.table.insert("", "end", values=(row["Name"], f"{row['Bytes']/2**30:.2f} GiB",
                                                                row["Layout"], row["Status"]))
                    self.rows[item] = row
                valid = [i for i, row in self.rows.items() if row["Compatible"]]
                self.status.set(f"{len(valid)} of {len(data)} matched. Select a disc." if data else
                                "Put your original Xbox USA .iso or .xiso in GameDisc, then click Rescan.")
                self.write(self.status.get() + "\n")
                if len(valid) == 1:
                    self.table.selection_set(valid[0])
                    self.table.see(valid[0])
                self.selection()
            else:
                self.write(data + "\n")
                self.status.set(data if kind == "success" else "Action failed. Check the log below.")
        self.root.after(80, self.poll)

    def close(self):
        if self.busy:
            messagebox.showinfo("Builder busy", "Wait for the current task to finish before closing.")
        else:
            self.root.destroy()


if __name__ == "__main__":
    window = tk.Tk()
    Builder(window)
    window.mainloop()
