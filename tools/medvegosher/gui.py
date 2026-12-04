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
from tkinter import filedialog, messagebox, scrolledtext, ttk

from tools.medvegosher import core, profiles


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
        self.geometry("840x785")
        self.minsize(745, 690)
        try:
            self.iconbitmap(str(resource("bjorni.ico")))
        except (tk.TclError, OSError):
            pass
        self.events = queue.Queue()
        self.working = False
        self.package = tk.StringVar(value=str(app_directory()))
        self.image_mode = tk.StringVar(value="bundled")
        self.external_bin = tk.StringVar()
        self.external_offset = tk.StringVar(value="0x0")
        self.profile_choice = tk.StringVar(value=profiles.DEFAULT_PROFILE.label)
        self.profile_note = tk.StringVar()
        self.profile_by_label = {p.label: p for p in profiles.PROFILES}
        self.port = tk.StringVar()
        self.speed = tk.StringVar(value=str(core.SPEED))
        self.wifi_ssid = tk.StringVar()
        self.wifi_pass = tk.StringVar()
        self.status = tk.StringVar(value="Выберите COM-порт и проверьте комплект.")
        self._layout()
        self._refresh_bins()
        self._profile_changed()
        self._ports()
        self.after(80, self._drain)

    def _layout(self):
        outer = ttk.Frame(self, padding=14)
        outer.pack(fill="both", expand=True)
        ttk.Label(outer, text="MedveGosher",
                  font=("Segoe UI", 19, "bold")).pack(anchor="w")
        ttk.Label(outer, text="Бйорни • Целевые платы MedveGoshi прежде других ESP32",
                  foreground="#555555").pack(anchor="w", pady=(1, 10))

        setup = ttk.LabelFrame(outer, text="Плата и комплект", padding=10)
        setup.pack(fill="x")
        board_row = ttk.Frame(setup)
        board_row.pack(fill="x", pady=(0, 7))
        ttk.Label(board_row, text="Плата:").pack(side="left")
        self.profile_combo = ttk.Combobox(
            board_row, textvariable=self.profile_choice,
            values=tuple(p.label for p in profiles.TARGET_PROFILES) +
                   tuple(p.label for p in profiles.OTHER_PROFILES),
            state="readonly", width=56)
        self.profile_combo.pack(side="left", fill="x", expand=True, padx=(8, 0))
        self.profile_combo.bind("<<ComboboxSelected>>", self._profile_changed)
        ttk.Label(setup, textvariable=self.profile_note, wraplength=695,
                  foreground="#8c3b1e").pack(anchor="w", pady=(0, 7))
        row = ttk.Frame(setup)
        row.pack(fill="x")
        ttk.Label(row, text="COM-порт:").pack(side="left")
        self.port_combo = ttk.Combobox(row, textvariable=self.port, width=15,
                                        state="readonly")
        self.port_combo.pack(side="left", padx=(8, 8))
        ttk.Button(row, text="Обновить список", command=self._ports).pack(side="left")
        ttk.Label(row, text="Скорость:").pack(side="left", padx=(18, 5))
        ttk.Combobox(row, textvariable=self.speed, width=10, state="readonly",
                     values=("921600", "460800", "115200")).pack(side="left")
        p = ttk.Frame(setup)
        p.pack(fill="x", pady=(9, 0))
        ttk.Label(p, text="Папка с BIN:").pack(side="left")
        ttk.Entry(p, textvariable=self.package).pack(side="left",
                     fill="x", expand=True, padx=8)
        ttk.Button(p, text="Обзор…", command=self._browse).pack(side="left")
        self.verify_button = ttk.Button(p, text="Проверить SHA256", command=self._verify)
        self.verify_button.pack(side="left", padx=(8, 0))

        source = ttk.Frame(setup)
        source.pack(fill="x", pady=(8, 0))
        ttk.Radiobutton(source, text="Комплект MedveGoshi (BIN + SHA256)",
                        variable=self.image_mode, value="bundled",
                        command=self._source_changed).pack(side="left")
        ttk.Radiobutton(source, text="Любой другой BIN: старая или сторонняя прошивка",
                        variable=self.image_mode, value="external",
                        command=self._source_changed).pack(side="left", padx=(16, 0))
        external = ttk.Frame(setup)
        external.pack(fill="x", pady=(7, 0))
        ttk.Label(external, text="Образ .bin:").pack(side="left")
        self.external_combo = ttk.Combobox(external, textvariable=self.external_bin,
                                            width=48)
        self.external_combo.pack(side="left", fill="x", expand=True, padx=7)
        self.external_combo.bind("<<ComboboxSelected>>", self._source_changed)
        self.external_combo.bind("<FocusOut>", self._source_changed)
        self.external_browse_button = ttk.Button(
            external, text="Выбрать файл…", command=self._browse_bin)
        self.external_browse_button.pack(side="left")
        self.external_refresh_button = ttk.Button(
            external, text="BIN рядом", command=self._refresh_bins)
        self.external_refresh_button.pack(side="left", padx=(6, 0))
        address_row = ttk.Frame(setup)
        address_row.pack(fill="x", pady=(6, 0))
        ttk.Label(address_row, text="Адрес записи:").pack(side="left")
        self.offset_combo = ttk.Combobox(address_row, textvariable=self.external_offset,
                                         width=13, values=("0x0", "0x1000", "0x10000",
                                                           "0x8000"), state="readonly")
        self.offset_combo.pack(side="left", padx=(8, 10))
        ttk.Label(address_row, text="0x0: полный образ; другой адрес — только по инструкции автора",
                  foreground="#8c3b1e").pack(side="left")

        actions = ttk.LabelFrame(outer, text="Прошивка и тестирование", padding=10)
        actions.pack(fill="x", pady=(12, 0))
        buttons = ttk.Frame(actions)
        buttons.pack(fill="x")
        self.actions = []
        for name, callback in (
                ("Заводская прошивка", self._factory),
                ("Обновить с сохранением", self._update),
                ("Проверить плату", self._probe),
                ("Тест MicroPython", self._device_test)):
            button = ttk.Button(buttons, text=name, command=callback)
            button.pack(side="left", fill="x", expand=True, padx=3)
            self.actions.append(button)
            if name == "Заводская прошивка":
                self.factory_button = button
            elif name == "Обновить с сохранением":
                self.update_button = button
            elif name == "Тест MicroPython":
                self.micropython_button = button
        ttk.Label(actions, wraplength=705, foreground="#8c3b1e",
                  text="Режим комплекта: парная заводская прошивка и обновление с "
                       "резервной копией. Режим другого BIN: запись выбранного файла "
                       "по заданному адресу, без автоматического восстановления "
                       "сохранений или настройки сторонней ОС.").pack(
                           anchor="w", pady=(8, 0))

        wifi = ttk.LabelFrame(outer, text="Wi-Fi через USB (обычный режим MicroPython)", padding=10)
        wifi.pack(fill="x", pady=(12, 0))
        w = ttk.Frame(wifi)
        w.pack(fill="x")
        ttk.Label(w, text="SSID:").pack(side="left")
        self.ssid_combo = ttk.Combobox(w, textvariable=self.wifi_ssid, width=28)
        self.ssid_combo.pack(side="left", padx=(7, 15))
        ttk.Label(w, text="Пароль:").pack(side="left")
        ttk.Entry(w, textvariable=self.wifi_pass, show="*", width=20).pack(
            side="left", padx=(7, 0), fill="x", expand=True)
        wr = ttk.Frame(wifi)
        wr.pack(fill="x", pady=(8, 0))
        scan = ttk.Button(wr, text="Сканировать сети платы", command=self._scan_wifi)
        scan.pack(side="left")
        apply = ttk.Button(wr, text="Сохранить Wi-Fi", command=self._save_wifi)
        apply.pack(side="left", padx=(12, 0))
        self.actions.extend((scan, apply))
        self.wifi_buttons = (scan, apply)
        ttk.Label(wifi, text="Пароль не записывается в журнал. После записи "
                           "Wi-Fi перезагрузите плату.",
                  foreground="#555555").pack(anchor="w", pady=(6, 0))

        ttk.Label(outer, textvariable=self.status, wraplength=720).pack(
            anchor="w", pady=(12, 5))
        self.log = scrolledtext.ScrolledText(outer, height=13, state="disabled",
                                            font=("Consolas", 9))
        self.log.pack(fill="both", expand=True)
        ttk.Label(outer, foreground="#555555", wraplength=730,
                  text="BOOT + RST — ROM-загрузчик; обычный запуск — для Wi-Fi "
                       "и резервных копий. ESP32-S3 определяется, но саму "
                       "модель платы ROM не сообщает. AMOLED V2 не поддерживается.").pack(
                       anchor="w", pady=(8, 0))

    def _selected_profile(self):
        return self.profile_by_label[self.profile_choice.get()]

    def _profile_changed(self, event=None):
        p = self._selected_profile()
        if self.image_mode.get() == "external":
            mode = "Сторонний BIN: ручная запись после проверки чипа и Flash"
        else:
            mode = ("Доступен комплект MedveGoshi" if p.flash_enabled
                    else "Для этой платы пока нет парного комплекта MedveGoshi")
        self.profile_note.set(p.description + " | " + mode)
        self._refresh_controls()

    def _refresh_controls(self):
        p = self._selected_profile()
        enabled = not self.working
        external = self.image_mode.get() == "external"
        for button in self.actions:
            button.configure(state="normal" if enabled else "disabled")
        self.factory_button.configure(
            text="Записать выбранный BIN" if external else "Заводская прошивка",
            state="normal" if enabled and
            ((external and bool(self.external_bin.get().strip()))
             or (not external and p.flash_enabled)) else "disabled")
        self.update_button.configure(
            state="normal" if enabled and not external and p.update_supported
            else "disabled")
        self.micropython_button.configure(
            state="normal" if enabled and not external and
            p.id == "lcdwiki-es3c28p" else "disabled")
        for button in self.wifi_buttons:
            button.configure(
                state="normal" if enabled and not external and p.wifi_supported
                else "disabled")
        self.profile_combo.configure(state="readonly" if enabled else "disabled")
        self.external_combo.configure(state="normal" if enabled and external else "disabled")
        self.offset_combo.configure(state="readonly" if enabled and external else "disabled")
        for button in (self.external_browse_button, self.external_refresh_button):
            button.configure(state="normal" if enabled and external else "disabled")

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
            if self.image_mode.get() == "external" else "Проверить SHA256")

    def _report(self, msg):
        self.events.put(("line", str(msg)))

    def _start(self, title, action):
        if self.working:
            return
        self.working = True
        self.status.set(title + "...")
        self._refresh_controls()
        def worker():
            try:
                action()
            except Exception as exc:
                self.events.put(("done", False, title + ": " + str(exc)))
            else:
                self.events.put(("done", True, title + ": готово"))
        threading.Thread(target=worker, daemon=True).start()

    def _drain(self):
        try:
            while True:
                kind, *data = self.events.get_nowait()
                if kind == "line":
                    self._append(data[0])
                elif kind == "set_ssid":
                    self.wifi_ssid.set(data[0])
                elif kind == "wifi_list":
                    self.ssid_combo.configure(values=data[0])
                elif kind == "prompt":
                    gate, message = data
                    gate["accepted"] = messagebox.askokcancel(
                        "MedveGosher", message)
                    gate["port"] = self.port.get()
                    gate["ready"].set()
                elif kind == "done":
                    ok, value = data
                    self.working = False
                    self.status.set(value)
                    self._append(value)
                    self._refresh_controls()
                    (messagebox.showinfo if ok else messagebox.showerror)(
                        "MedveGosher", value)
        except queue.Empty:
            pass
        self.after(80, self._drain)

    def _prompt_device(self, message):
        # Pauses only the worker. Tk dialogs always run on the GUI thread.
        gate = {"ready": threading.Event(), "accepted": False, "port": None}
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

    def _verify(self):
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
                "Плата: %s\\nФайл: %s\\nАдрес: %s\\nРазмер: %d байт\\n"
                "SHA256: %s\\n\\n"
                "Это внешний BIN. MedveGosher НЕ проверяет его поддержку "
                "дисплея, распиновку, разделы и сохранения. Восстановление "
                "из предыдущей версии не выполняется.\\n\\n"
                "Убедитесь, что файл и адрес предназначены для вашей платы. Записать?" %
                (profile.label, image.path.name, hex(image.offset),
                 image.size, image.sha256)):
                return
            port, baud = self.port.get(), int(self.speed.get())
            self._start("Запись внешнего BIN",
                        lambda: core.flash_external(
                            port, image.path, offset=image.offset,
                            report=self._report, baud=baud, profile=profile,
                            acknowledged=True))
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
        port, baud = self.port.get(), int(self.speed.get())
        ssid, password = self.wifi_ssid.get(), self.wifi_pass.get()
        def operation():
            pkg = self._bundle(profile, directory)
            core.flash(port, pkg.factory, self._report, baud=baud, profile=profile)
            if ssid:
                next_port = self._prompt_device(
                    "Заводская прошивка записана. Отпустите BOOT, перезапустите "
                    "плату, выберите нужный COM-порт и нажмите OK, "
                    "чтобы сохранить настройки Wi-Fi.")
                core.configure_wifi(next_port, ssid, password)
                self._report("Настройки Wi-Fi сохранены через USB без вывода пароля.")
            else:
                self._report("Для Wi-Fi откройте вкладку настройки после запуска устройства.")
        self._start("Заводская прошивка", operation)

    def _update(self):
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
        port, baud = self.port.get(), int(self.speed.get())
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
            core.flash(flash_port, pkg.factory, self._report, baud=baud, profile=profile)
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
        self._start("Обновление", operation)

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
    Flasher().mainloop()


if __name__ == "__main__":
    main()
