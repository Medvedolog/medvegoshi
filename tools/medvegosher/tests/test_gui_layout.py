"""Regression checks for the compact MedveGosher GUI.

AST tests run without any graphical session; the optional Windows smoke test
also checks the actual Tk widget tree without connecting to serial hardware.
"""
import ast
import os
from pathlib import Path
import unittest
from unittest.mock import patch

GUI_SOURCE = Path(__file__).resolve().parents[1] / "gui.py"


class TabbedLayoutTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.code = GUI_SOURCE.read_text(encoding="utf-8")
        cls.tree = ast.parse(cls.code)
        cls.flasher = next(
            item for item in cls.tree.body
            if isinstance(item, ast.ClassDef) and item.name == "Flasher")

    def method(self, name):
        return next(
            item for item in self.flasher.body
            if isinstance(item, ast.FunctionDef) and item.name == name)

    def test_lcdwiki_native_operations_refuse_other_selected_profiles(self):
        # Exercise the actual handlers before they can open a serial session.
        from types import SimpleNamespace
        messages = []
        ns = {"messagebox": SimpleNamespace(showwarning=lambda *args: messages.append(args))}
        for handler in ("_native_stage", "_install_oneclick"):
            method = self.method(handler)
            exec(compile(ast.Module(body=[method], type_ignores=[]),
                         str(GUI_SOURCE), "exec"), ns)
            for profile in ("waveshare-lcd-183", "waveshare-amoled-18-v1", "esp32s3-generic"):
                # No port/baud/install members exist: reaching them would fail this test.
                fake = SimpleNamespace(working=False, oneclick_available=True,
                                       image_mode=SimpleNamespace(get=lambda: "native"),
                                       _selected_profile=lambda: SimpleNamespace(id=profile))
                args = (True,) if handler == "_native_stage" else ()
                ns[handler](fake, *args)
                self.assertIn("LCDWIKI ES3C28P", messages[-1][1])
                if args:
                    ns[handler](fake, False)
                    self.assertIn("LCDWIKI ES3C28P", messages[-1][1])
        self.assertEqual(len(messages), 9)

    def test_log_is_not_stacked_below_flash_controls(self):
        layout = self.method("_layout")
        self.assertIn("self.notebook", ast.unparse(layout))
        self.assertNotIn("ScrolledText(", ast.unparse(layout))
        self.assertIn("ScrolledText(", ast.unparse(self.method("_layout_log")))
        self.assertIn("self.notebook.select(self.log_tab)",
                      ast.unparse(self.method("_show_log")))

    def test_five_tabs_and_compact_window(self):
        self.assertEqual(self.code.count("self.notebook.add(tab, text=label)"), 1)
        labels = [node.value for node in ast.walk(self.method("_layout"))
                  if isinstance(node, ast.Constant) and isinstance(node.value, str)]
        for label in ("Прошивка", "Wi-Fi", "Диагностика", "USB-монитор", "Журнал"):
            self.assertIn(label, labels)
        init = ast.unparse(self.method("__init__"))
        self.assertIn("self.geometry('780x610')", init)
        self.assertIn("self.minsize(680, 520)", init)

    def test_modes_remain_separate_and_operations_are_connected(self):
        self.assertIn("self.bundle_panel.pack_forget()",
                      ast.unparse(self.method("_update_source_panel")))
        self.assertIn("self.external_panel.pack_forget()",
                      ast.unparse(self.method("_update_source_panel")))
        self.assertIn("self._profile_changed()",
                      ast.unparse(self.method("_source_changed")))
        self.assertIn("self._update_source_panel()",
                      ast.unparse(self.method("_profile_changed")))
        self.assertIn("self.v1_panel.pack_forget()",
                      ast.unparse(self.method("_update_source_panel")))
        self.assertIn("self._install_v1()",
                      ast.unparse(self.method("_factory")))
        for callback in ("self._factory", "self._update",
                         "self._scan_wifi", "self._save_wifi",
                         "self._probe", "self._device_test"):
            self.assertIn(callback, self.code)
        refresh = ast.unparse(self.method("_refresh_controls"))
        self.assertIn("self.factory_button.configure", refresh)
        self.assertIn("self.update_button.configure", refresh)
        self.assertIn("self.wifi_buttons", refresh)

    @unittest.skipUnless(os.name == "nt", "Optional Tk smoke test on Windows CI")
    def test_tk_runtime_tabs_and_mode_switch(self):
        try:
            import tkinter as tk
            from tools.medvegosher import gui
            with patch("tools.medvegosher.core.ports", return_value=[]):
                window = gui.Flasher()
        except tk.TclError as exc:
            self.skipTest("Windows runner has no interactive desktop: %s" % exc)
        try:
            window.update_idletasks()
            names = tuple(window.notebook.tab(tab, "text")
                          for tab in window.notebook.tabs())
            self.assertEqual(names, ("Прошивка", "Wi-Fi",
                                     "Диагностика", "USB-монитор", "Журнал"))
            self.assertEqual(window.bundle_panel.winfo_manager(), "pack")
            self.assertEqual(window.external_panel.winfo_manager(), "")
            window.profile_choice.set(next(
                label for label, p in window.profile_by_label.items()
                if p.id == "waveshare-amoled-18-v1"))
            window._profile_changed()
            self.assertEqual(window.bundle_panel.winfo_manager(), "")
            self.assertEqual(window.v1_panel.winfo_manager(), "pack")
            self.assertEqual(str(window.factory_button["state"]), "disabled")
            self.assertEqual(str(window.update_button["state"]), "disabled")
            window.image_mode.set("external")
            window.external_bin.set("example.bin")
            window._source_changed()
            window.update_idletasks()
            self.assertEqual(window.bundle_panel.winfo_manager(), "")
            self.assertEqual(window.external_panel.winfo_manager(), "pack")
            self.assertEqual(str(window.factory_button["state"]), "normal")
            window._show_log()
            self.assertEqual(window.notebook.select(), str(window.log_tab))
            window._append("Test output")
            self.assertIn("Test output", window.log.get("1.0", "end"))
        finally:
            window.destroy()


if __name__ == "__main__":
    unittest.main()
