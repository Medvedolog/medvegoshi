"""MedveGosher GUI, a self-contained win64 ES3C28P utility after PyInstaller.

Windows users need neither Python nor command-line esptool/mpremote.
All long USB operations run outside tkinter's main thread.
"""
import datetime
import os
from pathlib import Path
import queue
import sys
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, scrolledtext, simpledialog, ttk

from tools.medvegosher import core, native_fresh, native_v1, native_v2, oneclick, profiles


def app_directory():
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parents[2]


def resource(name):
    return Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent)) / name


class Flasher(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("MedveGosher — Бйорни")
        self.geometry("780x610")
        self.minsize(680, 520)
        try:
            self.iconbitmap(str(resource("bjorni.ico")))
        except (tk.TclError, OSError):
            pass
        self.events = queue.Queue()
        self.working = False
        self.monitor_stop = None
        self.monitor_status = tk.StringVar(value="Монитор остановлен")
        self.package = tk.StringVar(value=str(app_directory()))
        # Only the dedicated EXE contains this immutable build-time resource.
        self.oneclick_dir = resource("native_oneclick") if getattr(sys, "frozen", False) else None
        self.oneclick_available = bool(self.oneclick_dir and
                                       (self.oneclick_dir / "oneclick.json").is_file())
        self.v1_dir = resource("native_amoled_v1") if getattr(sys, "frozen", False) else None
        self.v1_available = bool(self.v1_dir and all(
            (self.v1_dir / name).is_file() for name in (native_v1.ARCHIVE, native_v1.PIN)))
        self.v2_dir = resource("native_amoled_v2") if getattr(sys, "frozen", False) else None
        self.v2_available = bool(self.v2_dir and all(
            (self.v2_dir / name).is_file() for name in (native_v2.ARCHIVE, native_v2.PIN)))
        self.image_mode = tk.StringVar(value="oneclick" if self.oneclick_available else "bundled")
        self.external_bin = tk.StringVar()
        self.native_zip = tk.StringVar()
        self.external_offset = tk.StringVar(value="0x0")
        self.profile_choice = tk.StringVar(value=(
            profiles.BY_ID[native_v2.BOARD].label if self.v2_available and not self.oneclick_available
            else profiles.BY_ID[native_v1.BOARD].label if self.v1_available and not self.oneclick_available
            else profiles.DEFAULT_PROFILE.label))
        self.profile_note = tk.StringVar()
        self.profile_by_label = {p.label: p for p in profiles.PROFILES}
        self.port = tk.StringVar()
        self.speed = tk.StringVar(value=str(core.SPEED))
        self.flash_percent = tk.IntVar(value=0)
        self.wifi_ssid = tk.StringVar()
        self.wifi_pass = tk.StringVar()
        self.status = tk.StringVar(value="Выберите COM-порт и проверьте комплект.")
        self._layout()
        self._refresh_bins()
        self._profile_changed()
        self._ports()
        self.after(80, self._drain)
        self.protocol("WM_DELETE_WINDOW", self._close)

    def _close(self):
        if self.working:
            messagebox.showwarning("MedveGosher", "Операция ещё идёт. Дождитесь её завершения.")
            return
        if self.monitor_stop is not None:
            self.monitor_stop.set()
        self.destroy()

    def _layout(self):
        """Keep device selection and status visible; move secondary tools to tabs."""
        outer = ttk.Frame(self, padding=(12, 10))
        outer.pack(fill="both", expand=True)

        title_row = ttk.Frame(outer)
        title_row.pack(fill="x", pady=(0, 7))
        ttk.Label(title_row, text="MedveGosher",
                  font=("Segoe UI", 18, "bold")).pack(side="left")
        ttk.Label(title_row, text="Бйорни • Windows x64 • ESP32",
                  foreground="#555555").pack(side="right", pady=(9, 0))

        device = ttk.LabelFrame(outer, text="Устройство", padding=(10, 7))
        device.pack(fill="x")
        board_row = ttk.Frame(device)
        board_row.pack(fill="x")
        ttk.Label(board_row, text="Плата:", width=11).pack(side="left")
        self.profile_combo = ttk.Combobox(
            board_row, textvariable=self.profile_choice,
            values=tuple(p.label for p in profiles.TARGET_PROFILES) +
                   tuple(p.label for p in profiles.OTHER_PROFILES),
            state="readonly", width=56)
        self.profile_combo.pack(side="left", fill="x", expand=True, padx=(4, 0))
        self.profile_combo.bind("<<ComboboxSelected>>", self._profile_changed)

        connection = ttk.Frame(device)
        connection.pack(fill="x", pady=(7, 0))
        ttk.Label(connection, text="COM-порт:", width=11).pack(side="left")
        self.port_combo = ttk.Combobox(
            connection, textvariable=self.port, state="readonly", width=12)
        self.port_combo.pack(side="left", padx=(4, 6))
        self.port_refresh_button = ttk.Button(
            connection, text="Обновить", command=self._ports)
        self.port_refresh_button.pack(side="left")
        ttk.Label(connection, text="Скорость:").pack(side="left", padx=(18, 5))
        self.speed_combo = ttk.Combobox(
            connection, textvariable=self.speed, width=11, state="normal",
            values=tuple(str(n) for n in core.BAUD_PRESETS))
        self.speed_combo.pack(side="left")

        self.notebook = ttk.Notebook(outer)
        self.notebook.pack(fill="both", expand=True, pady=(10, 7))
        self.flash_tab = ttk.Frame(self.notebook, padding=(12, 10))
        self.wifi_tab = ttk.Frame(self.notebook, padding=(12, 10))
        self.diag_tab = ttk.Frame(self.notebook, padding=(12, 10))
        self.monitor_tab = ttk.Frame(self.notebook, padding=(8, 8))
        self.log_tab = ttk.Frame(self.notebook, padding=(8, 8))
        for tab, label in (
                (self.flash_tab, "Прошивка"),
                (self.wifi_tab, "Wi-Fi"),
                (self.diag_tab, "Диагностика"),
                (self.monitor_tab, "USB-монитор"),
                (self.log_tab, "Журнал")):
            self.notebook.add(tab, text=label)

        self._layout_flash()
        self._layout_wifi()
        self._layout_diagnostics()
        self._layout_monitor()
        self._layout_log()

        status_row = ttk.LabelFrame(outer, text="Ход операции", padding=(8, 4))
        status_row.pack(fill="x", before=self.notebook, pady=(7, 0))
        ttk.Label(status_row, textvariable=self.status,
                  wraplength=560).pack(side="left", fill="x", expand=True)
        ttk.Button(status_row, text="Открыть журнал",
                   command=self._show_log).pack(side="right", padx=(8, 0))
        self.busy_bar = ttk.Progressbar(
            status_row, mode="indeterminate", length=95)
        self.flash_bar = ttk.Progressbar(
            status_row, mode="determinate", maximum=100, length=140,
            variable=self.flash_percent)
        self.percent_label = ttk.Label(status_row, text="0%")

    def _layout_flash(self):
        tab = self.flash_tab
        ttk.Label(tab, textvariable=self.profile_note,
                  foreground="#8c3b1e", wraplength=680,
                  justify="left").pack(anchor="w", fill="x", pady=(0, 8))

        source = ttk.LabelFrame(tab, text="Источник прошивки", padding=(10, 8))
        source.pack(fill="x")
        ttk.Radiobutton(
            source, text="Комплект MedveGoshi (BIN + SHA256)",
            variable=self.image_mode, value="bundled",
            command=self._source_changed).pack(anchor="w")
        ttk.Radiobutton(
            source, text="Старая версия или сторонний BIN",
            variable=self.image_mode, value="external",
            command=self._source_changed).pack(anchor="w", pady=(4, 0))

        ttk.Radiobutton(
            source, text="ES3C28P Native с нуля (16 МиБ, эксперимент)",
            variable=self.image_mode, value="native",
            command=self._source_changed).pack(anchor="w", pady=(4, 0))

        if self.oneclick_available:
            ttk.Radiobutton(
                source, text="ES3C28P Native: установка одной кнопкой (16 МиБ, тестовая)",
                variable=self.image_mode, value="oneclick",
                command=self._source_changed).pack(anchor="w", pady=(4, 0))

        self.source_host = ttk.Frame(tab)
        self.source_host.pack(fill="x", pady=(8, 0))
        self.bundle_panel = ttk.Frame(self.source_host)
        row = ttk.Frame(self.bundle_panel)
        row.pack(fill="x")
        ttk.Label(row, text="Комплект:").pack(side="left")
        ttk.Entry(row, textvariable=self.package).pack(
            side="left", fill="x", expand=True, padx=(7, 7))
        ttk.Button(row, text="Папка…", command=self._browse).pack(side="left")

        self.v1_panel = ttk.Frame(self.source_host)
        ttk.Label(self.v1_panel,
                  text="Встроенный комплект AMOLED V1" if self.v1_available else
                  "В этой версии EXE встроенного комплекта AMOLED V1 нет.",
                  wraplength=670).pack(side="left")
        self.v2_panel = ttk.Frame(self.source_host)
        ttk.Label(self.v2_panel, wraplength=670,
                  text="Встроенный комплект AMOLED V2: полная игра, звук, Wi-Fi и диагностика."
                  if self.v2_available else
                  "В этой версии EXE нет встроенного комплекта AMOLED V2.").pack(anchor="w")
        self.v2_skip_backup = tk.BooleanVar(value=False)
        self.v2_skip_backup_button = ttk.Checkbutton(
            self.v2_panel, text="Не делать новый бэкап (вся Flash будет стёрта)",
            variable=self.v2_skip_backup)
        self.v2_skip_backup_button.pack(anchor="w", pady=(5, 0))
        self.native_panel = ttk.Frame(self.source_host)
        ttk.Label(self.native_panel, text="ZIP Native:").pack(side="left")
        ttk.Entry(self.native_panel, textvariable=self.native_zip,
                  state="readonly").pack(side="left", fill="x", expand=True, padx=7)
        self.native_browse_button = ttk.Button(self.native_panel, text="ZIP…",
                                               command=self._browse_native)
        self.native_browse_button.pack(side="left")
        self.native_zip.trace_add("write", lambda *_: self._refresh_controls())

        self.external_panel = ttk.Frame(self.source_host)
        ext_row = ttk.Frame(self.external_panel)
        ext_row.pack(fill="x")
        ttk.Label(ext_row, text="BIN:").pack(side="left")
        self.external_combo = ttk.Combobox(
            ext_row, textvariable=self.external_bin, width=44)
        self.external_combo.pack(side="left", fill="x", expand=True, padx=7)
        self.external_combo.bind("<<ComboboxSelected>>", self._source_changed)
        self.external_combo.bind("<FocusOut>", self._source_changed)
        self.external_browse_button = ttk.Button(
            ext_row, text="Файл…", command=self._browse_bin)
        self.external_browse_button.pack(side="left")
        self.external_refresh_button = ttk.Button(
            ext_row, text="BIN рядом", command=self._refresh_bins)
        self.external_refresh_button.pack(side="left", padx=(6, 0))
        offset_row = ttk.Frame(self.external_panel)
        offset_row.pack(fill="x", pady=(7, 0))
        ttk.Label(offset_row, text="Адрес:").pack(side="left")
        self.offset_combo = ttk.Combobox(
            offset_row, textvariable=self.external_offset,
            width=13, values=("0x0", "0x1000", "0x10000", "0x8000"),
            state="disabled")
        self.offset_combo.pack(side="left", padx=(7, 12))
        ttk.Label(
            offset_row, text="0x0 — полный образ; другой адрес — по инструкции автора",
            foreground="#8c3b1e").pack(side="left")

        self.verify_button = ttk.Button(
            tab, text="Проверить комплект / SHA256", command=self._verify)
        self.verify_button.pack(anchor="w", pady=(9, 0))

        actions = ttk.LabelFrame(tab, text="Запись", padding=(10, 9))
        actions.pack(fill="x", pady=(11, 0))
        action_row = ttk.Frame(actions)
        action_row.pack(fill="x")
        self.actions = []
        self.factory_button = ttk.Button(
            action_row, text="Заводская прошивка", command=self._factory)
        self.factory_button.pack(side="left", fill="x", expand=True, padx=(0, 5))
        self.update_button = ttk.Button(
            action_row, text="Обновить с сохранением", command=self._update)
        self.update_button.pack(side="left", fill="x", expand=True, padx=(5, 0))
        self.actions.extend((self.factory_button, self.update_button))
        self.flash_note = tk.StringVar()
        ttk.Label(actions, textvariable=self.flash_note,
                  wraplength=680, justify="left", foreground="#555555").pack(
                      anchor="w", fill="x", pady=(8, 0))
        self._update_source_panel()

    def _layout_wifi(self):
        tab = self.wifi_tab
        ttk.Label(
            tab, text="Настройка сети по USB в обычном режиме MicroPython.",
            font=("Segoe UI", 11, "bold")).pack(anchor="w", pady=(0, 12))
        network = ttk.LabelFrame(tab, text="Подключение", padding=(12, 10))
        network.pack(fill="x")
        ssid = ttk.Frame(network)
        ssid.pack(fill="x")
        ttk.Label(ssid, text="SSID:", width=11).pack(side="left")
        self.ssid_combo = ttk.Combobox(
            ssid, textvariable=self.wifi_ssid, width=35)
        self.ssid_combo.pack(side="left", fill="x", expand=True, padx=(5, 0))
        password = ttk.Frame(network)
        password.pack(fill="x", pady=(9, 0))
        ttk.Label(password, text="Пароль:", width=11).pack(side="left")
        ttk.Entry(
            password, textvariable=self.wifi_pass, show="*").pack(
                side="left", fill="x", expand=True, padx=(5, 0))
        buttons = ttk.Frame(network)
        buttons.pack(fill="x", pady=(12, 0))
        scan = ttk.Button(
            buttons, text="Найти сети платы", command=self._scan_wifi)
        scan.pack(side="left")
        apply = ttk.Button(
            buttons, text="Сохранить Wi-Fi", command=self._save_wifi)
        apply.pack(side="left", padx=(10, 0))
        self.actions.extend((scan, apply))
        self.wifi_buttons = (scan, apply)
        ttk.Label(
            tab, text="Для записи Wi-Fi выйдите из режима BOOT и запустите "
                      "прошивку обычным способом. Пароль не выводится в журнал. "
                      "После записи настроек перезагрузите плату.",
            foreground="#555555", wraplength=680,
            justify="left").pack(anchor="w", fill="x", pady=(12, 0))

    def _layout_diagnostics(self):
        tab = self.diag_tab
        rom = ttk.LabelFrame(tab, text="ESP32 ROM — режим BOOT + RST",
                             padding=(12, 10))
        rom.pack(fill="x")
        self.probe_button = ttk.Button(
            rom, text="Определить чип и Flash", command=self._probe)
        self.probe_button.pack(anchor="w")
        ttk.Label(
            rom, text="Без записи Flash. Проверяются семейство ESP32 и размер "
                      "памяти. Определение чипа само по себе не подтверждает "
                      "модель платы или совместимость стороннего BIN.",
            wraplength=680, foreground="#555555",
            justify="left").pack(anchor="w", pady=(7, 0))

        mpy = ttk.LabelFrame(tab, text="MicroPython — обычный запуск",
                             padding=(12, 10))
        mpy.pack(fill="x", pady=(12, 0))
        self.micropython_button = ttk.Button(
            mpy, text="Тест MicroPython / I²C",
            command=self._device_test)
        self.micropython_button.pack(anchor="w")
        ttk.Label(
            mpy, text="Проверка памяти, I²C и нативных модулей ES3C28P. "
                      "Дисплей, сенсор и звук дополнительно проверяются "
                      "через меню самой платы.",
            wraplength=680, foreground="#555555",
            justify="left").pack(anchor="w", pady=(7, 0))
        self.pet_bench_button = ttk.Button(
            mpy, text="Замер производительности питомцев",
            command=self._pet_benchmark)
        self.pet_bench_button.pack(anchor="w", pady=(9, 0))
        ttk.Label(mpy, text="RGB565: реальный тест вне экрана. FPS и время запуска "
                  "питомца отображаются только при наличии телеметрии игры; "
                  "тест через REPL может прервать текущую анимацию.",
                  foreground="#555555", wraplength=650).pack(anchor="w", pady=(5, 0))
        self.actions.extend((self.probe_button, self.micropython_button,
                             self.pet_bench_button))
        ttk.Button(
            tab, text="Посмотреть результаты в журнале",
            command=self._show_log).pack(anchor="w", pady=(14, 0))

    def _layout_monitor(self):
        tab = self.monitor_tab
        row = ttk.Frame(tab)
        row.pack(fill="x", pady=(0, 6))
        self.monitor_start_button = ttk.Button(row, text="Начать чтение",
                                               command=self._start_monitor)
        self.monitor_start_button.pack(side="left")
        self.monitor_stop_button = ttk.Button(row, text="Остановить",
                                              command=self._stop_monitor)
        self.monitor_stop_button.pack(side="left", padx=6)
        ttk.Button(row, text="Копировать", command=self._copy_monitor).pack(side="right")
        ttk.Label(tab, textvariable=self.monitor_status).pack(anchor="w")
        ttk.Label(tab, text="115200 · Только чтение. После переподключения ждёт тот же COM. "
                            "Если Windows дала другой COM, остановите монитор и выберите новый.",
                  wraplength=620).pack(anchor="w", pady=(2, 6))
        self.monitor_log = scrolledtext.ScrolledText(
            tab, state="disabled", font=("Consolas", 10), height=10, wrap="word")
        self.monitor_log.pack(fill="both", expand=True)

    def _copy_monitor(self):
        self.clipboard_clear()
        self.clipboard_append(self.monitor_log.get("1.0", "end-1c"))

    def _append_monitor(self, text):
        self.monitor_log.configure(state="normal")
        self.monitor_log.insert("end", text)
        count = self.monitor_log.count("1.0", "end", "chars")
        if count and count[0] > 131072:
            self.monitor_log.delete("1.0", "end-131072c")
        self.monitor_log.configure(state="disabled")
        self.monitor_log.see("end")

    def _start_monitor(self):
        from tools.medvegosher import serial_monitor
        if self.working or self.monitor_stop is not None:
            return
        port = self.port.get()
        if not port:
            messagebox.showwarning("USB-монитор", "Выберите COM-порт.")
            return
        self.monitor_stop = stop = threading.Event()
        self.monitor_status.set(f"Открываю {port}…")
        self._append_monitor(f"\n--- {port} / 115200 ---\n")
        self._refresh_controls()

        def worker():
            try:
                serial_monitor.listen(port, stop, lambda kind, value:
                                      self.events.put(("monitor_" + kind, value)))
            except Exception as exc:
                self.events.put(("monitor_text", f"\nОшибка монитора: {exc}\n"))
            finally:
                self.events.put(("monitor_done",))

        threading.Thread(target=worker, daemon=True).start()

    def _stop_monitor(self):
        if self.monitor_stop is not None:
            self.monitor_stop.set()
            self.monitor_status.set("Закрываю COM-порт…")
            self.monitor_stop_button.configure(state="disabled")

    def _layout_log(self):
        tab = self.log_tab
        toolbar = ttk.Frame(tab)
        toolbar.pack(fill="x", pady=(0, 7))
        ttk.Label(toolbar, text="Журнал операций и диагностики",
                  font=("Segoe UI", 10, "bold")).pack(side="left")
        ttk.Button(toolbar, text="Очистить",
                   command=self._clear_log).pack(side="right", padx=(5, 0))
        ttk.Button(toolbar, text="Копировать",
                   command=self._copy_log).pack(side="right")
        self.log = scrolledtext.ScrolledText(
            tab, state="disabled", font=("Consolas", 10),
            wrap="word", height=12)
        self.log.pack(fill="both", expand=True)

    def _update_source_panel(self):
        self.bundle_panel.pack_forget()
        self.external_panel.pack_forget()
        self.native_panel.pack_forget()
        self.v1_panel.pack_forget()
        self.v2_panel.pack_forget()
        if self.image_mode.get() == "native":
            self.native_panel.pack(fill="x")
        elif self.image_mode.get() == "external":
            self.external_panel.pack(fill="x")
        elif self._is_v1_bundle():
            self.v1_panel.pack(fill="x")
        elif self._is_v2_bundle():
            self.v2_panel.pack(fill="x")
        elif self.image_mode.get() != "oneclick":
            self.bundle_panel.pack(fill="x")

    def _show_log(self):
        self.notebook.select(self.log_tab)

    def _clear_log(self):
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.configure(state="disabled")

    def _copy_log(self):
        value = self.log.get("1.0", "end-1c")
        self.clipboard_clear()
        self.clipboard_append(value)

    def _selected_profile(self):
        return self.profile_by_label[self.profile_choice.get()]

    def _is_v1_bundle(self):
        return self.image_mode.get() == "bundled" and self._selected_profile().id == native_v1.BOARD

    def _is_v2_bundle(self):
        return self.image_mode.get() == "bundled" and self._selected_profile().id == native_v2.BOARD

    def _profile_changed(self, event=None):
        self._update_source_panel()
        p = self._selected_profile()
        if self._is_v1_bundle():
            self.profile_note.set(p.description)
            self.flash_note.set("Только AMOLED V1. Два чтения Flash и проверенный бэкап, затем отдельное "
                                "подтверждение стирания. Обновления и перенос старых сохранений отключены.")
            self._refresh_controls()
            return
        if self._is_v2_bundle():
            self.profile_note.set(p.description)
            self.flash_note.set("По умолчанию перед записью создаётся проверенный бэкап. "
                                "Чистая установка всегда стирает сохранения.")
            self._refresh_controls()
            return
        if self.image_mode.get() == "oneclick":
            self.profile_note.set("Только LCDWIKI ES3C28P 16 МиБ. Проверьте маркировку платы.")
            self.flash_note.set("Полный проверенный бэкап, подтверждение стирания, затем сразу игра. "
                                "LittleFS подготовится на первом запуске. Старая прошивка и сохранения не переносятся.")
            self._refresh_controls()
            return
        if self.image_mode.get() == "native":
            self.profile_note.set("Только LCDWIKI ES3C28P 16 МиБ. Проверьте маркировку платы.")
            self.flash_note.set("Этап 1: проверенный полный бэкап, затем чистая запись. "
                                "После подготовки LittleFS на плате выберите её COM и этап 2.")
            self._refresh_controls()
            return
        if self.image_mode.get() == "external":
            mode = "Сторонний BIN: ручная запись после проверки чипа и Flash"
        else:
            mode = ("Доступен комплект MedveGoshi" if p.flash_enabled
                    else "Для этой платы пока нет парного комплекта MedveGoshi")
        self.profile_note.set(p.description + " | " + mode)
        self.flash_note.set(
            "Штатный образ: полная запись или обновление с резервной копией."
            if self.image_mode.get() == "bundled" else
            "Внешний BIN: ручной адрес; совместимость и сохранения не гарантируются.")
        self._refresh_controls()

    def _refresh_controls(self):
        p = self._selected_profile()
        enabled = not self.working and self.monitor_stop is None
        self.monitor_start_button.configure(state="normal" if enabled else "disabled")
        self.monitor_stop_button.configure(
            state="normal" if self.monitor_stop is not None else "disabled")
        self.port_combo.configure(state="readonly" if enabled else "disabled")
        self.port_refresh_button.configure(state="normal" if enabled else "disabled")
        external = self.image_mode.get() == "external"
        native = self.image_mode.get() == "native"
        for button in self.actions:
            button.configure(state="normal" if enabled else "disabled")
        self.native_browse_button.configure(state="normal" if enabled else "disabled")
        v2_ready = enabled and self._is_v2_bundle() and self.v2_available
        self.v2_skip_backup_button.configure(state="normal" if v2_ready else "disabled")
        if self.image_mode.get() == "oneclick":
            ready = enabled and self.oneclick_available and p.id == "lcdwiki-es3c28p"
            self.factory_button.configure(text="Установить Native с нуля",
                                          state="normal" if ready else "disabled")
            self.verify_button.configure(state="normal" if ready else "disabled")
            for button in (self.update_button, self.micropython_button,
                           self.pet_bench_button, *self.wifi_buttons):
                button.configure(state="disabled")
            self.profile_combo.configure(state="readonly" if enabled else "disabled")
            self.speed_combo.configure(state="normal" if enabled else "disabled")
            return
        if native:
            ready = enabled and p.id == "lcdwiki-es3c28p" and bool(self.native_zip.get())
            self.factory_button.configure(text="1. Бэкап и чистая установка",
                                          state="normal" if ready else "disabled")
            self.update_button.configure(text="2. Записать игру после LittleFS",
                                         state="normal" if ready else "disabled")
            self.verify_button.configure(state="normal" if ready else "disabled")
            for button in (self.micropython_button, self.pet_bench_button, *self.wifi_buttons):
                button.configure(state="disabled")
            self.profile_combo.configure(state="readonly" if enabled else "disabled")
            self.speed_combo.configure(state="normal" if enabled else "disabled")
            return
        if self._is_v1_bundle():
            ready = enabled and self.v1_available
            self.factory_button.configure(text="Установить AMOLED V1 с нуля",
                                          state="normal" if ready else "disabled")
            self.verify_button.configure(state="normal" if ready else "disabled")
            for button in (self.update_button, self.micropython_button,
                           self.pet_bench_button, *self.wifi_buttons):
                button.configure(state="disabled")
            self.profile_combo.configure(state="readonly" if enabled else "disabled")
            self.speed_combo.configure(state="normal" if enabled else "disabled")
            return
        if p.id == native_v2.BOARD:
            ready = enabled and self._is_v2_bundle() and self.v2_available
            self.factory_button.configure(text="Чистая установка AMOLED V2",
                                          state="normal" if ready else "disabled")
            self.verify_button.configure(state="normal" if ready else "disabled")
            for button in (self.update_button, self.micropython_button,
                           self.pet_bench_button, *self.wifi_buttons):
                button.configure(state="disabled")
            self.profile_combo.configure(state="readonly" if enabled else "disabled")
            self.speed_combo.configure(state="normal" if enabled else "disabled")
            return
        self.factory_button.configure(
            text="Записать выбранный BIN" if external else "Заводская прошивка",
            state="normal" if enabled and
            ((external and bool(self.external_bin.get().strip()))
             or (not external and p.flash_enabled)) else "disabled")
        self.update_button.configure(
            text="Обновить с сохранением", state="normal" if enabled and not external and p.update_supported
            else "disabled")
        self.micropython_button.configure(
            state="normal" if enabled and not external and
            p.id == "lcdwiki-es3c28p" else "disabled")
        self.pet_bench_button.configure(
            state="normal" if enabled and not external and
            p.id == "lcdwiki-es3c28p" else "disabled")
        for button in self.wifi_buttons:
            button.configure(
                state="normal" if enabled and not external and p.wifi_supported
                else "disabled")
        self.profile_combo.configure(state="readonly" if enabled else "disabled")
        self.speed_combo.configure(state="normal" if enabled else "disabled")
        self.external_combo.configure(
            state="normal" if enabled and external else "disabled")
        self.offset_combo.configure(
            state="normal" if enabled and external else "disabled")
        for button in (self.external_browse_button, self.external_refresh_button):
            button.configure(
                state="normal" if enabled and external else "disabled")
        self.verify_button.configure(
            state="normal" if enabled and
            ((external and bool(self.external_bin.get().strip()))
             or (not external and p.flash_enabled)) else "disabled")

    def _append(self, msg):
        self.log.configure(state="normal")
        self.log.insert("end", str(msg).rstrip() + "\n")
        self.log.see("end")
        self.log.configure(state="disabled")

    def _ports(self):
        try:
            discovered = core.ports()
        except Exception as exc:
            self._append("COM: " + str(exc))
            return
        values = [p for p, _ in discovered]
        self.port_combo.configure(values=values)
        if values and self.port.get() not in values:
            self.port.set(values[0])
        self._append("COM: " + (", ".join("%s (%s)" % (p, label)
                                        for p, label in discovered) or "нет устройств"))

    def _browse(self):
        value = filedialog.askdirectory(initialdir=self.package.get(),
                                         title="Папка с заводской прошивкой")
        if value:
            self.package.set(value)
            self._refresh_bins()

    def _refresh_bins(self):
        found = tuple(dict.fromkeys(
            core.local_firmware_bins(app_directory()) +
            core.local_firmware_bins(self.package.get())))
        self.external_combo.configure(values=found)

    def _browse_native(self):
        path = filedialog.askopenfilename(title="Выберите проверенный ZIP ES3C28P Native",
                                          filetypes=(("Комплект Native", "*.zip"),))
        if path:
            self.native_zip.set(path)

    def _native_stage(self, initial):
        if self.working or self.image_mode.get() != "native":
            return
        if self._selected_profile().id != "lcdwiki-es3c28p":
            messagebox.showwarning("Native", "Выберите профиль LCDWIKI ES3C28P.")
            return
        port, baud, archive = self.port.get(), self._baud(), self.native_zip.get()
        if baud is None or not port or not archive:
            messagebox.showwarning("Native", "Выберите COM-порт, скорость и проверенный ZIP.")
            return
        if initial:
            if not messagebox.askyesno("Маркировка платы",
                    f"На {port} подключена плата с маркировкой LCDWIKI ES3C28P? "
                    "ESP32-S3 сам по себе не подтверждает модель. Переведите плату в BOOT."):
                return
            folder = filedialog.askdirectory(title="Пустая папка для полного бэкапа Flash")
            if not folder:
                return
        else:
            if not messagebox.askyesno("LittleFS",
                    "Эта плата после этапа 1 показала «LittleFS подготовлена» или "
                    "«LittleFS уже смонтирована»? Затем переведите её в BOOT и "
                    "выберите её текущий COM-порт. Если COM изменился, нажмите «Нет» "
                    "и обновите список портов перед повтором."):
                return
            receipt = filedialog.askopenfilename(
                title="Выберите native-stage1.json из папки бэкапа",
                filetypes=(("Контрольный файл Native", "*.json"),))
            if not receipt:
                return

        def operation():
            images = native_fresh.load_kit(archive)
            if not initial:
                mac = native_fresh.load_receipt(receipt)
            with native_fresh.connect(port, baud, self._report) as device:
                if initial:
                    # Modal confirmation asks only for consent; the verified
                    # serial session stays open; a changed UI port cancels erase.
                    native_fresh.initial_install(device, images, folder, lambda:
                        self._prompt_device(f"Полный дамп платы на {port} прочитан дважды и проверен. "
                        "Стереть ВСЮ Flash, включая заводскую прошивку и сохранения?") == port,
                        self._report)
                    self._report("Проверьте экран и тач. В «Хранилище (новое)» нажмите "
                                 "«Подготовить» дважды; затем выберите этап 2. "
                                 "Сохраните дамп и контрольный файл вместе.")
                else:
                    native_fresh.finish_install(device, images, mac, self._report)
        self._start("Native: этап 1" if initial else "Native: этап 2", operation)

    def _browse_bin(self):
        name = filedialog.askopenfilename(
            title="Выберите BIN из любой версии / от любого производителя",
            initialdir=str(app_directory()),
            filetypes=(("Прошивки ESP32", "*.bin"), ("Все файлы", "*.*")))
        if name:
            self.external_bin.set(name)
            self._source_changed()

    def _source_changed(self, event=None):
        self._profile_changed()
        self.verify_button.configure(
            text="Проверить BIN / SHA256"
            if self.image_mode.get() == "external" else
            "Проверить комплект / SHA256")

    def _report(self, msg):
        self.events.put(("line", str(msg)))

    def _progress(self, percent):
        self.events.put(("progress", int(percent)))

    def _stage(self, label):
        self.events.put(("stage", label))

    def _transfer(self, category, index, count, percent):
        self.events.put(("transfer", category, index, count, percent))

    def _show_stage(self, label):
        self.status.set(label)
        self.flash_percent.set(0)
        self.flash_bar.pack_forget()
        self.percent_label.pack_forget()
        if not self.busy_bar.winfo_manager():
            self.busy_bar.pack(side="right", padx=(8, 0))
            self.busy_bar.start(12)

    def _show_percent(self, pct):
        if not self.flash_bar.winfo_manager():
            self.busy_bar.stop()
            self.busy_bar.pack_forget()
            self.flash_bar.pack(side="right", padx=(8, 0))
            self.percent_label.pack(side="right", padx=(4, 0))
        self.flash_percent.set(pct)
        self.percent_label.configure(text="%d%%" % pct)

    def _baud(self):
        try:
            return core.parse_baud(self.speed.get())
        except ValueError as exc:
            messagebox.showerror("Скорость COM", str(exc))
            return None

    def _start(self, title, action, flashing=False, success=None):
        if self.working or self.monitor_stop is not None:
            return
        self.working = True
        self.status.set(title + "...")
        self._refresh_controls()
        self.flash_percent.set(0)
        self._flashing = flashing
        # Show a spinner until esptool actually reports a percentage.
        # Backup/ROM-probe stages do not have a meaningful flash percentage.
        self.busy_bar.pack(side="right", padx=(8, 0))
        self.busy_bar.start(12)
        def worker():
            try:
                action()
            except Exception as exc:
                self.events.put(("done", False, title + ": " + str(exc)))
            else:
                self.events.put(("done", True, success or title + ": готово"))
        threading.Thread(target=worker, daemon=True).start()

    def _drain(self):
        try:
            while True:
                kind, *data = self.events.get_nowait()
                if kind == "monitor_text":
                    self._append_monitor(data[0])
                elif kind == "monitor_status":
                    if self.monitor_stop is not None and not self.monitor_stop.is_set():
                        self.monitor_status.set(data[0])
                elif kind == "monitor_done":
                    self.monitor_stop = None
                    self.monitor_status.set("Монитор остановлен")
                    self._refresh_controls()
                elif kind == "line":
                    self._append(data[0])
                elif kind == "stage":
                    self._show_stage(data[0])
                elif kind == "transfer":
                    category, index, count, pct = data
                    if category == "write":
                        self.status.set(f"Запись прошивки: блок {index}/{count}")
                    self._show_percent(pct)
                elif kind == "progress":
                    pct = max(0, min(100, data[0]))
                    if self._flashing and pct >= self.flash_percent.get():
                        self._show_percent(pct)
                elif kind == "set_ssid":
                    self.wifi_ssid.set(data[0])
                elif kind == "wifi_list":
                    self.ssid_combo.configure(values=data[0])
                elif kind == "prompt":
                    gate, message = data
                    gate["accepted"] = messagebox.askokcancel(
                        "MedveGosher", message,
                        default="cancel" if gate.get("default_cancel") else "ok")
                    gate["port"] = self.port.get()
                    gate["ready"].set()
                elif kind == "done":
                    ok, value = data
                    self.working = False
                    self.status.set(value)
                    self._append(value)
                    self._refresh_controls()
                    self.busy_bar.stop()
                    self.busy_bar.pack_forget()
                    self.flash_bar.pack_forget()
                    self.percent_label.pack_forget()
                    self._flashing = False
                    if not ok:
                        self._show_log()
                    (messagebox.showinfo if ok else messagebox.showerror)(
                        "MedveGosher", value)
        except queue.Empty:
            pass
        self.after(80, self._drain)

    def _prompt_device(self, message, *, default_cancel=False):
        # Pauses only the worker. Tk dialogs always run on the GUI thread.
        gate = {"ready": threading.Event(), "accepted": False, "port": None,
                "default_cancel": default_cancel}
        self.events.put(("prompt", gate, message))
        gate["ready"].wait()
        if not gate["accepted"]:
            raise RuntimeError("Операция отменена пользователем")
        return gate["port"]

    def _bundle(self, profile, directory):
        package = core.Bundle(directory, profile)
        self._report("Проверка комплекта (SHA256 + связность firmware/app)...")
        digest = package.verify()
        self._report("Комплект ES3C28P проверен. Индекс игры: " + digest[:16] + "...")
        return package

    def _selected_port(self):
        port = self.port.get()
        if not port:
            raise ValueError("COM-порт не выбран")
        return port

    def _install_oneclick(self):
        if self.working or not self.oneclick_available:
            return
        if self._selected_profile().id != "lcdwiki-es3c28p":
            messagebox.showwarning("Native", "Выберите профиль LCDWIKI ES3C28P.")
            return
        port, baud = self.port.get(), self._baud()
        if not port or baud is None:
            messagebox.showwarning("Native", "Выберите COM-порт и скорость.")
            return
        if not messagebox.askyesno("Маркировка платы",
                f"На {port} подключена LCDWIKI ES3C28P 16 МиБ? "
                "Чип ESP32-S3 сам по себе не подтверждает модель. Переведите плату в BOOT."):
            return
        folder = filedialog.askdirectory(title="Пустая папка для полного бэкапа Flash")
        if not folder:
            return
        def operation():
            with native_fresh.connect(port, baud, self._report) as device:
                oneclick.install(device, self.oneclick_dir, folder, lambda:
                    self._prompt_device(f"Полный дамп платы на {port} прочитан дважды и проверен. "
                    "Стереть ВСЮ Flash, включая заводскую прошивку и сохранения?") == port,
                    self._report)
        self._start("Чистая установка Native", operation)

    def _install_v1(self):
        if self.working or not self._is_v1_bundle() or not self.v1_available:
            return
        port, baud = self.port.get(), self._baud()
        if not port or baud is None:
            messagebox.showwarning("AMOLED V1", "Выберите COM-порт и скорость.")
            return
        if not messagebox.askyesno("Подтверждение ревизии",
                f"На {port} подключена именно Waveshare ESP32-S3-Touch-AMOLED-1.8 V1 "
                "(SH8601 + FT3168)? Сверьте маркировку платы. Наличие ESP32-S3 и 16 МиБ "
                "не отличает V1 от V2. Переведите V1 в BOOT."):
            return
        folder = filedialog.askdirectory(title="Пустая папка для полного бэкапа Flash")
        if not folder:
            return

        def operation():
            self._stage("Проверка комплекта AMOLED V1")
            kit = native_v1.load_bundled(self.v1_dir)
            self._stage(f"Подключение к плате на {port}")
            with native_fresh.connect(port, baud, self._report, transfer=self._transfer) as device:
                native_v1.install(device, kit, folder, lambda:
                    self._prompt_device(f"Полный дамп платы на {port} прочитан дважды и проверен. "
                    "Стереть ВСЮ Flash, включая заводскую прошивку и сохранения, "
                    "и записать новую разметку AMOLED V1?") == port, self._report, stage=self._stage)

        self._start("Чистая установка AMOLED V1", operation,
                    success="AMOLED V1: прошивка записана и сверена")

    def _install_v2(self):
        if (self.working or self.monitor_stop is not None
                or not self._is_v2_bundle() or not self.v2_available):
            return
        port, baud = self.port.get(), self._baud()
        if not port or baud is None:
            messagebox.showwarning("AMOLED V2", "Выберите COM-порт и скорость.")
            return
        skip_backup = self.v2_skip_backup.get()
        self.v2_skip_backup.set(False)  # Consent never carries to the next attempt.
        revision = simpledialog.askstring(
            "Подтверждение ревизии",
            f"Сверьте маркировку платы на {port}: Waveshare ESP32-S3-Touch-AMOLED-1.8 V2 "
            "(CO5300 + CST820). ROM не отличает V2 от V1. Переведите плату в BOOT "
            "и введите V2 только если маркировка совпадает.", parent=self)
        if revision is None or revision.strip() != "V2":
            return
        folder = None
        if not skip_backup:
            folder = filedialog.askdirectory(title="Пустая папка для полного бэкапа Flash")
            if not folder:
                return
        resource_dir = self.v2_dir
        scope = f"Стереть ВСЮ Flash платы на {port}, включая прошивку и сохранения, и записать AMOLED V2?"
        if skip_backup:
            confirmation = ("Новый бэкап НЕ будет создан. Без прежнего дампа восстановить "
                            "текущее содержимое нельзя.\n\n" + scope)
        else:
            confirmation = ("Полный дамп прочитан дважды и проверен.\n\n" + scope)

        def operation():
            self._stage("Проверка комплекта AMOLED V2")
            kit = native_v2.load_bundled(resource_dir)
            self._stage(f"Подключение к плате на {port}")
            with native_fresh.connect(port, baud, self._report, transfer=self._transfer) as device:
                native_v2.install(device, kit, folder, lambda:
                    self._prompt_device(confirmation, default_cancel=skip_backup) == port,
                    self._report, stage=self._stage, skip_backup=skip_backup)

        self._start("Чистая установка AMOLED V2", operation, flashing=True,
                    success="AMOLED V2: прошивка записана и сверена")

    def _verify(self):
        if self._is_v2_bundle():
            if self.v2_available:
                folder = self.v2_dir
                def verify_v2():
                    kit = native_v2.load_bundled(folder)
                    self._report("Проверены SHA256, разметка и полный комплект AMOLED V2: " + kit.commit[:8])
                self._start("Проверка комплекта AMOLED V2", verify_v2)
            return
        if self._is_v1_bundle():
            if self.v1_available:
                def verify_v1():
                    kit = native_v1.load_bundled(self.v1_dir)
                    self._report("Проверены SHA256, разметка и образы AMOLED V1: " + kit.commit[:8])
                self._start("Проверка комплекта AMOLED V1", verify_v1)
            return
        if self.image_mode.get() == "oneclick":
            if self.oneclick_available:
                def verify():
                    commit, _ = oneclick.load_bundled(self.oneclick_dir)
                    self._report("Проверены SHA256 трёх встроенных образов: " + commit[:8])
                self._start("Проверка встроенной прошивки", verify)
            return
        if self.image_mode.get() == "native":
            archive = self.native_zip.get()
            self._start("Проверка ZIP Native", lambda: native_fresh.load_kit(archive))
            return
        profile, directory = self._selected_profile(), self.package.get()
        if self.image_mode.get() == "external":
            filename, offset = self.external_bin.get(), self.external_offset.get()
            def operation():
                image = core.inspect_external_bin(filename, offset)
                self._report("Проверка файла: %s (%d байт), адрес %s" %
                             (image.path, image.size, hex(image.offset)))
                self._report("SHA256: " + image.sha256)
                if not image.starts_with_esp_header:
                    self._report("Нет ESP-заголовка в начале. Это бывает у "
                                 "объединённых BIN; формат не подтверждён.")
                self._report("Аппаратная совместимость определяется отдельно "
                             "при записи в ROM-загрузчике.")
            self._start("Проверка внешнего BIN", operation)
            return
        if not profile.flash_enabled:
            messagebox.showwarning("Профиль", "Для выбранной платы ещё нет "
                                   "проверенного заводского пакета.")
            return
        self._start("Проверка комплекта",
                    lambda: self._bundle(profile, directory))

    def _factory(self):
        if self._selected_profile().id == native_v2.BOARD:
            self._install_v2()
            return
        if self._is_v1_bundle():
            self._install_v1()
            return
        if self.image_mode.get() == "oneclick":
            self._install_oneclick()
            return
        if self.image_mode.get() == "native":
            self._native_stage(initial=True)
            return
        profile = self._selected_profile()
        directory = self.package.get()
        if self.image_mode.get() == "external":
            if not self.port.get():
                messagebox.showwarning("COM", "Выберите COM-порт")
                return
            try:
                image = core.inspect_external_bin(
                    self.external_bin.get(), self.external_offset.get())
            except (ValueError, OSError) as exc:
                messagebox.showerror("Неподходящий BIN", str(exc))
                return
            if not messagebox.askyesno(
                "Ручная прошивка — подтверждение",
                "Плата: %s\nФайл: %s\nАдрес: %s\nРазмер: %d байт\n"
                "SHA256: %s\n\n"
                "Это внешний BIN. MedveGosher НЕ проверяет его поддержку "
                "дисплея, распиновку, разделы и сохранения. ROM не различает ревизии платы; "
                "сверьте маркировку, в том числе AMOLED V1 и V2. Восстановление "
                "из предыдущей версии не выполняется.\n\n"
                "Убедитесь, что файл и адрес предназначены для вашей платы. Записать?" %
                (profile.label, image.path.name, hex(image.offset),
                 image.size, image.sha256)):
                return
            baud = self._baud()
            if baud is None:
                return
            port = self.port.get()
            self._start("Запись внешнего BIN",
                        lambda: core.flash_external(
                            port, image.path, offset=image.offset,
                            report=self._report, baud=baud, profile=profile,
                            acknowledged=True, progress=self._progress,
                            expected_image=image), flashing=True)
            return
        profile = profiles.require_flashable(profile)
        if not self.port.get():
            messagebox.showwarning("COM", "Выберите COM-порт")
            return
        if not messagebox.askyesno("Стереть устройство?",
                "Заводская прошивка заменит все 16 МиБ Flash, включая сохранения.\n"
                "Это ESP32-S3 LCDWIKI ES3C28P?\n"
                "Для входа в загрузчик удерживайте BOOT, нажмите RST, отпустите BOOT."):
            return
        baud = self._baud()
        if baud is None:
            return
        port = self.port.get()
        ssid, password = self.wifi_ssid.get(), self.wifi_pass.get()
        def operation():
            pkg = self._bundle(profile, directory)
            core.flash(port, pkg.factory, self._report, baud=baud, profile=profile,
                       progress=self._progress)
            if ssid:
                next_port = self._prompt_device(
                    "Заводская прошивка записана. Отпустите BOOT, перезапустите "
                    "плату, выберите нужный COM-порт и нажмите OK, "
                    "чтобы сохранить настройки Wi-Fi.")
                core.configure_wifi(next_port, ssid, password)
                self._report("Настройки Wi-Fi сохранены через USB без вывода пароля.")
            else:
                self._report("Для Wi-Fi откройте вкладку настройки после запуска устройства.")
        self._start("Заводская прошивка", operation, flashing=True)

    def _update(self):
        if self._selected_profile().id == native_v2.BOARD:
            messagebox.showwarning("AMOLED V2", "Этот комплект только для чистой установки.")
            return
        if self._is_v1_bundle():
            messagebox.showwarning("AMOLED V1", "Этот комплект только для чистой установки.")
            return
        if self.image_mode.get() == "native":
            self._native_stage(initial=False)
            return
        if self.image_mode.get() == "external":
            messagebox.showwarning(
                "Обновление", "Для стороннего BIN предусмотрена только "
                "ручная запись. Сохранение данных зависит от чужой разметки.")
            return
        profile = profiles.require_flashable(self._selected_profile())
        if not profile.update_supported:
            messagebox.showwarning("Профиль", "Обновление на этой плате не поддерживается")
            return
        directory = self.package.get()
        if not self.port.get():
            messagebox.showwarning("COM", "Выберите COM-порт")
            return
        if not messagebox.askyesno("Обновление с резервированием",
                "1) Сохранить известные пользовательские файлы в Documents.\n"
                "2) Записать новый 16-МиБ factory BIN.\n"
                "3) Восстановить сохранённые файлы.\n\n"
                "Нестандартные файлы не сохраняются. Начать?"):
            return
        baud = self._baud()
        if baud is None:
            return
        port = self.port.get()
        ssid, password = self.wifi_ssid.get(), self.wifi_pass.get()
        folder = Path.home() / "Documents" / "MedveGoshi backups" / (
            datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
        def operation():
            pkg = self._bundle(profile, directory)
            self._report("Режим 1/3: перед BOOT загрузите обычную игру для чтения файлов.")
            core.backup(port, folder, self._report)
            self._report("Резервная копия сохранена: " + str(folder))
            flash_port = self._prompt_device(
                "Резервная копия сохранена. Переведите плату в загрузчик: "
                "удерживайте BOOT, нажмите и отпустите RST, отпустите BOOT. "
                "При изменении COM-порта выберите новый порт и нажмите OK.")
            self._report("Режим 2/3: заводская запись нового комплекта...")
            try:
                core.flash(flash_port, pkg.factory, self._report, baud=baud,
                           profile=profile, progress=self._progress)
            except Exception:
                self._report("ОШИБКА ЗАПИСИ: автоматический откат Flash невозможен. "
                             "Устройство может не загружаться.")
                self._report("Резервная копия файлов сохранена: " + str(folder))
                self._report("Восстановление: повторно запишите рабочий factory BIN "
                             "в режиме BOOT, затем восстановите файлы из копии.")
                raise
            restore_port = self._prompt_device(
                "Заводская запись завершена. Отпустите BOOT и запустите "
                "MicroPython (RST). Укажите текущий COM-порт для "
                "восстановления сохранений, затем нажмите OK.")
            self._report("Режим 3/3: восстановление файлов MicroPython...")
            try:
                core.restore(restore_port, folder, self._report)
            except Exception:
                self._report("Восстановление не завершено. Копия осталась: " + str(folder))
                raise
            self._report("Сохранения восстановлены: " + str(folder))
            if ssid:
                core.configure_wifi(restore_port, ssid, password)
                self._report("Wi-Fi задан в новом комплекте.")
        self._start("Обновление", operation, flashing=True)

    def _probe(self):
        port, selected = self.port.get(), self._selected_profile()
        def operation():
            hardware = core.probe(port, self._report)
            if hardware.chip != selected.chip:
                self._report("ВНИМАНИЕ: обнаружен %s, выбран профиль %s" %
                             (hardware.chip, selected.chip))
            elif selected.flash_bytes and hardware.flash_bytes != selected.flash_bytes:
                self._report("ВНИМАНИЕ: размер Flash не соответствует профилю")
            else:
                self._report("Совпадает семейство процессора. "
                             "Модель платы подтвердите по маркировке!")
        self._start("Определение ESP32 / Flash", operation)

    def _device_test(self):
        port = self.port.get()
        def operation():
            self._report("Проверка MicroPython и штатной аппаратуры через USB...")
            result = core.micropython_diagnostics(port)
            self._report(result)
            self._report("Ожидаемые I²C адреса: 0x18 ES8311, 0x38 FT6336G.")
            self._report("Экран, звук и сенсор проверьте также в меню самой платы.")
        self._start("Тест MicroPython", operation)

    def _pet_benchmark(self):
        port = self.port.get()
        if not port:
            messagebox.showwarning("COM", "Выберите COM-порт")
            return
        if not messagebox.askyesno("Замер производительности",
                "Тест подключается к REPL и может остановить игру. "
                "Он измеряет скорость RGB565 вне экрана, но не реальный FPS "
                "дисплея. Продолжить?"):
            return
        def operation():
            self._report("ESP32: графический RGB565-микробенчмарк...")
            self._report(core.pet_performance_diagnostics(port))
            self._report("OFFSCREEN-FPS не равен FPS питомца на дисплее. "
                         "Точный FPS требует /medvegoshi/perf.json от прошивки.")
        self._start("Замер графики / питомцев", operation)

    def _save_wifi(self):
        port, ssid, password = self.port.get(), self.wifi_ssid.get(), self.wifi_pass.get()
        def operation():
            core.configure_wifi(port, ssid, password)
            self._report("Wi-Fi сохранён на устройстве. Пароль не выводился в журнал.")
        self._start("Настройка Wi-Fi", operation)

    def _scan_wifi(self):
        port = self.port.get()
        def operation():
            names = core.scan_wifi(port)
            self._report("Найденные сети: " + ", ".join(names))
            self.events.put(("wifi_list", names))
            if len(names) == 1:
                self.events.put(("set_ssid", names[0]))
        self._start("Сканирование Wi-Fi", operation)


def main():
    # The frozen EXE must be testable on Windows CI, not only its .py sources.
    # This mode creates the real Tk widgets and then exits without touching USB.
    if len(sys.argv) == 3 and sys.argv[1] == "--smoke-test":
        import json
        destination = Path(sys.argv[2]).resolve()
        import traceback
        original_ports = core.ports
        window = None
        # The windowed PyInstaller bootloader hides stderr. Always report
        # startup failures as JSON instead of opening a blocking error dialog.
        try:
            destination.write_text(
                json.dumps({"ok": False, "stage": "starting"}), encoding="utf-8")
            core.ports = lambda: []
            window = Flasher()
            window.update_idletasks()
            tabs = [window.notebook.tab(tab, "text")
                    for tab in window.notebook.tabs()]
            assert tabs == ["Прошивка", "Wi-Fi", "Диагностика", "USB-монитор", "Журнал"]
            assert window.profile_combo.winfo_exists()
            assert str(window.speed_combo.cget("state")) == "normal"
            assert core.parse_baud(window.speed.get()) == core.SPEED
            oneclick_commit = None
            if window.oneclick_available:
                assert window.image_mode.get() == "oneclick"
                assert str(window.factory_button.cget("state")) == "normal"
                assert str(window.update_button.cget("state")) == "disabled"
                oneclick_commit, _ = oneclick.load_bundled(window.oneclick_dir)
            v2_kit = None
            if window.v2_available:
                assert window._is_v2_bundle()
            window.image_mode.set("bundled")
            window.profile_choice.set(profiles.BY_ID[native_v2.BOARD].label)
            window._source_changed()
            assert window.v2_panel.winfo_manager() == "pack"
            assert not window.v2_skip_backup.get()
            assert str(window.v2_skip_backup_button.cget("state")) == (
                "normal" if window.v2_available else "disabled")
            assert str(window.update_button.cget("state")) == "disabled"
            assert str(window.factory_button.cget("state")) == (
                "normal" if window.v2_available else "disabled")
            if window.v2_available:
                v2_kit = native_v2.load_bundled(window.v2_dir)
                assert v2_kit.audio and v2_kit.wifi
            window.image_mode.set("external")
            window._source_changed()
            window.external_bin.set("wrong-revision.bin")
            assert str(window.factory_button.cget("state")) == "disabled"
            assert str(window.verify_button.cget("state")) == "disabled"
            window.external_bin.set("")
            v1_kit = None
            window.image_mode.set("bundled")
            window.profile_choice.set(profiles.BY_ID[native_v1.BOARD].label)
            window._source_changed()
            window.update_idletasks()
            assert window.v1_panel.winfo_manager() == "pack"
            assert window.bundle_panel.winfo_manager() == ""
            assert str(window.update_button.cget("state")) == "disabled"
            assert str(window.wifi_buttons[0].cget("state")) == "disabled"
            assert str(window.factory_button.cget("state")) == (
                "normal" if window.v1_available else "disabled")
            if window.v1_available:
                v1_kit = native_v1.load_bundled(window.v1_dir)
            window.profile_choice.set(profiles.DEFAULT_PROFILE.label)
            window.image_mode.set("native")
            window._source_changed()
            window.update_idletasks()
            assert window.native_panel.winfo_manager() == "pack"
            assert window.bundle_panel.winfo_manager() == ""
            assert str(window.profile_combo.cget("state")) == "readonly", repr(window.profile_combo.cget("state"))
            assert str(window.factory_button.cget("state")) == "disabled", repr(window.factory_button.cget("state"))
            window.native_zip.set("mock-native.zip")
            assert str(window.factory_button.cget("state")) == "normal", repr(window.factory_button.cget("state"))
            assert str(window.update_button.cget("state")) == "normal", repr(window.update_button.cget("state"))
            assert str(window.wifi_buttons[0].cget("state")) == "disabled", repr(window.wifi_buttons[0].cget("state"))
            # The wrong profile never exposes either Native install action.
            window.profile_choice.set(profiles.BY_ID[native_v1.BOARD].label)
            window._profile_changed()
            assert str(window.factory_button.cget("state")) == "disabled"
            assert str(window.update_button.cget("state")) == "disabled"
            window.profile_choice.set(profiles.DEFAULT_PROFILE.label)
            window.image_mode.set("bundled")
            window._source_changed()
            assert window.native_panel.winfo_manager() == ""
            assert str(window.profile_combo.cget("state")) == "readonly", repr(window.profile_combo.cget("state"))
            stub_path = core.verify_esptool_stub_data()
            destination.write_text(
                json.dumps({"ok": True, "tabs": tabs,
                            "stub_file": str(stub_path),
                            "oneclick_commit": oneclick_commit,
                            "v2_commit": v2_kit.commit if v2_kit else None,
                            "v1_commit": v1_kit.commit if v1_kit else None,
                            "v1_audio": v1_kit.audio if v1_kit else False,
                            "v1_wifi": v1_kit.wifi if v1_kit else False,
                            "frozen": bool(getattr(sys, "frozen", False))},
                           ensure_ascii=False), encoding="utf-8")
        except BaseException as exc:
            destination.write_text(
                json.dumps({"ok": False, "error": str(exc),
                            "traceback": traceback.format_exc()},
                           ensure_ascii=False), encoding="utf-8")
        finally:
            core.ports = original_ports
            if window is not None:
                window.destroy()
        return
    Flasher().mainloop()


if __name__ == "__main__":
    main()
