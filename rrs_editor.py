#!/usr/bin/env python3
"""Road Rash (.RRS) save editor — Windows GUI (tkinter, no dependencies).

Run:  python rrs_editor.pyw          (double-click on Windows)
      python rrs_editor.pyw FILE.RRS

The checksum at 0x00 is recomputed on every save, so edited saves load
instead of being rejected as "a bogus Road Rash Save file".
"""
from __future__ import annotations

import os
import sys
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

from rrs import KNOWN_BIKES, SaveFile, checksum  # noqa: F401

BIKE_CHOICES = [f"{bid:02X} - {name}" for bid, name in sorted(KNOWN_BIKES.items())] + [
    "custom"
]


class Editor(ttk.Frame):
    def __init__(self, master: tk.Tk, path: str | None = None):
        super().__init__(master, padding=12)
        self.pack(fill="both", expand=True)
        self.save_file: SaveFile | None = None
        self._building = False

        self._build()
        if path:
            self.load(path)

    # ------------------------------------------------------------------
    def _build(self) -> None:
        master = self.master
        master.title("Road Rash save editor")
        master.geometry("640x500")
        master.minsize(600, 460)

        bar = ttk.Frame(self)
        bar.grid(row=0, column=0, columnspan=2, sticky="ew")
        bar.columnconfigure(0, weight=1)
        self.path_var = tk.StringVar(value="No save loaded")
        ttk.Label(bar, textvariable=self.path_var, foreground="gray").grid(row=0, column=0, sticky="w")
        ttk.Button(bar, text="Open .RRS...", command=self.ask_open).grid(row=0, column=1, sticky="e")

        ttk.Separator(self).grid(row=1, column=0, columnspan=2, sticky="ew", pady=8)

        form = ttk.Frame(self)
        form.grid(row=2, column=0, columnspan=2, sticky="ew")
        form.columnconfigure(1, weight=1)

        ttk.Label(form, text="Player name").grid(row=0, column=0, sticky="w", padx=(0, 10), pady=5)
        self.name_var = tk.StringVar()
        self.name_entry = ttk.Entry(form, textvariable=self.name_var)
        self.name_entry.grid(row=0, column=1, sticky="ew", pady=5)

        ttk.Label(form, text="Cash ($)").grid(row=1, column=0, sticky="w", padx=(0, 10), pady=5)
        self.cash_var = tk.StringVar()
        self.cash_entry = ttk.Entry(form, textvariable=self.cash_var)
        self.cash_entry.grid(row=1, column=1, sticky="ew", pady=5)
        ttk.Label(form, text="0 to 4,294,967,295", foreground="gray").grid(row=1, column=2, sticky="w", padx=(10, 0))

        ttk.Label(form, text="Bike (byte 0x0C)").grid(row=2, column=0, sticky="w", padx=(0, 10), pady=5)
        self.bike_var = tk.StringVar()
        self.bike_box = ttk.Combobox(form, textvariable=self.bike_var, values=BIKE_CHOICES, state="readonly")
        self.bike_box.grid(row=2, column=1, sticky="ew", pady=5)
        self.bike_custom = ttk.Spinbox(form, from_=0, to=255, width=5)
        self.bike_custom.grid(row=2, column=2, sticky="w", padx=(10, 0))
        self.bike_box.bind("<<ComboboxSelected>>", lambda _e: self._sync_bike_widgets())

        info = ttk.LabelFrame(self, text="Read-only file state", padding=8)
        info.grid(row=3, column=0, columnspan=2, sticky="ew", pady=(10, 0))
        info.columnconfigure(1, weight=1)

        rows = [
            ("Header bytes 0x08-0x0F", "header_value"),
            ("Checksum stored (0x00)", "stored_value"),
            ("Checksum computed", "computed_value"),
            ("File status", "status_value"),
        ]
        self.info_labels = {}
        for i, (label, key) in enumerate(rows):
            ttk.Label(info, text=label).grid(row=i, column=0, sticky="w", padx=(0, 12), pady=2)
            lbl = ttk.Label(info, text="-")
            lbl.grid(row=i, column=1, sticky="w", pady=2)
            self.info_labels[key] = lbl

        ttk.Label(self, text="Raw file (160 bytes, hex)").grid(row=4, column=0, columnspan=2, sticky="w", pady=(12, 2))
        self.hex_text = tk.Text(self, height=6, font=("Consolas", 9), wrap="none")
        self.hex_text.grid(row=5, column=0, columnspan=2, sticky="nsew")
        self.rowconfigure(5, weight=1)
        self.columnconfigure(0, weight=1)

        buttons = ttk.Frame(self)
        buttons.grid(row=6, column=0, columnspan=2, sticky="ew", pady=(12, 0))
        buttons.columnconfigure(0, weight=1)
        self.save_btn = ttk.Button(buttons, text="Save (keeps a .bak)", command=self.save)
        self.save_btn.grid(row=0, column=2, sticky="e")
        ttk.Button(buttons, text="Revert", command=self.revert).grid(row=0, column=1, padx=6)
        self._set_enabled(False)

    # ------------------------------------------------------------------
    def _set_enabled(self, enabled: bool) -> None:
        state = "normal" if enabled else "disabled"
        for w in (self.name_entry, self.cash_entry, self.save_btn):
            w.configure(state=state)
        self.bike_box.configure(state="readonly" if enabled else "disabled")
        self.bike_custom.configure(state=state)

    def _sync_bike_widgets(self) -> None:
        if self._building:
            return
        choice = self.bike_var.get()
        if choice == "custom":
            self.bike_custom.configure(state="normal")
        elif " - " in choice:
            self.bike_custom.set(int(choice.split(" - ")[0], 16))

    def _refresh_info(self) -> None:
        sf = self.save_file
        if not sf:
            return
        self.info_labels["header_value"].configure(text=sf.header_hex)
        self.info_labels["stored_value"].configure(text=f"{sf.stored_checksum:#010x}")
        self.info_labels["computed_value"].configure(text=f"{sf.computed_checksum:#010x}")
        status, colour = ("OK - the game will accept this file", "green") if sf.checksum_ok else (
            "stale checksum - Save rewrites it and the game will accept the file", "dark orange")
        if not sf.checksum_ok:
            status = "stale checksum - Save rewrites it and the game will accept the file"
        self.info_labels["status_value"].configure(text=status, foreground=colour)

        self.hex_text.configure(state="normal")
        self.hex_text.delete("1.0", "end")
        for off in range(0, 160, 16):
            chunk = sf.data[off:off + 16]
            self.hex_text.insert("end", f"{off:04X}  " + " ".join(f"{b:02X}" for b in chunk) + "\n")
        self.hex_text.configure(state="disabled")

    # ------------------------------------------------------------------
    def ask_open(self) -> None:
        path = filedialog.askopenfilename(
            title="Open a Road Rash save",
            filetypes=[("Road Rash save", "*.rrs *.RRS"), ("All files", "*.*")],
        )
        if path:
            self.load(path)

    def load(self, path: str) -> None:
        try:
            sf = SaveFile.load(path)
        except (OSError, ValueError) as exc:
            messagebox.showerror("Cannot open", str(exc))
            return
        self.save_file = sf
        self.pristine = bytearray(sf.data)
        self.path_var.set(os.path.basename(path) + "  (" + os.path.dirname(os.path.abspath(path)) + ")")
        self.master.title(f"Road Rash save editor - {os.path.basename(path)}")

        self._building = True
        self.name_var.set(sf.name)
        self.cash_var.set(str(sf.cash))
        if sf.bike_id in KNOWN_BIKES:
            self.bike_var.set(f"{sf.bike_id:02X} - {KNOWN_BIKES[sf.bike_id]}")
        else:
            self.bike_var.set("custom")
        self.bike_custom.set(sf.bike_id)
        self._building = False

        self._set_enabled(True)
        self._refresh_info()

    def revert(self) -> None:
        if not self.save_file:
            return
        self.save_file.data[:] = self.pristine
        self.load(self.save_file.path)

    def save(self) -> None:
        sf = self.save_file
        if not sf:
            return
        try:
            cash = int(self.cash_var.get().replace(",", "").replace("$", "").strip() or "0")
            bike = int(self.bike_custom.get())
        except ValueError:
            messagebox.showerror("Bad value", "Cash and bike id must be whole numbers.")
            return
        try:
            sf.cash = cash
            sf.bike_id = bike
            sf.name = self.name_var.get()
        except ValueError as exc:
            messagebox.showerror("Bad value", str(exc))
            return

        try:
            target = sf.save()
        except OSError as exc:
            messagebox.showerror("Write failed", str(exc))
            return
        self.pristine = bytearray(sf.data)
        self._refresh_info()
        messagebox.showinfo(
            "Saved",
            f"Wrote {target}\nChecksum {sf.stored_checksum:#010x} - the game will accept it.\n"
            f"Original kept as {os.path.basename(target)}.bak",
        )


def main() -> None:
    root = tk.Tk()
    try:
        root.call("tk", "scaling", 1.2)
    except tk.TclError:
        pass
    Editor(root, sys.argv[1] if len(sys.argv) > 1 else None)
    root.mainloop()


if __name__ == "__main__":
    main()
