import os
import sys
import unittest
import queue
from pathlib import Path
from unittest.mock import patch, Mock
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import Builder as ui


class BuilderTests(unittest.TestCase):
    def test_arguments(self):
        name = "My game [USA] & $Test '1'.iso"
        args, env = ui.command(name, True, True)
        self.assertNotIn(name, " ".join(args))
        self.assertEqual(name, env["URBZ_SELECTED_DISC"])
        self.assertEqual(["-WholeDisc", "-Offline"], args[-2:])
        self.assertIn("-ScanJson", ui.command()[0])
        self.assertNotIn("-WholeDisc", ui.command(name)[0])

    def test_selection(self):
        window = ui.Builder.__new__(ui.Builder)
        window.build = Mock()
        window.busy = False
        window.chosen = Mock(return_value={"Compatible": False})
        window.selection()
        window.build.configure.assert_called_with(state="disabled")
        window.chosen.return_value["Compatible"] = True
        window.selection()
        window.build.configure.assert_called_with(state="normal")
        window.busy = True
        window.selection()
        window.build.configure.assert_called_with(state="disabled")

    @patch("Builder.subprocess.Popen")
    def test_result(self, proc):
        child=proc.return_value.__enter__.return_value
        child.wait.return_value=0
        child.stdout.read.return_value='\ufeff[{"Name":"ABC.iso","Compatible":true}]'
        q=queue.Queue()
        ui.worker(q,None,False,False)
        self.assertEqual(q.get_nowait(),("rows",[{"Name":"ABC.iso","Compatible":True}]))
        child.stdout=["first line\n"]
        child.wait.return_value=1
        ui.worker(q,"ABC.iso",False,False)
        self.assertEqual(q.get_nowait(),("log","first line\n"))
        self.assertEqual(q.get_nowait()[0],"error")

    @unittest.skipUnless(os.name=="nt" or os.environ.get("DISPLAY"), "requires graphical desktop")
    def test_window(self):
        win=ui.tk.Tk()
        try:
            win.withdraw()
            with patch.object(ui.Builder,"run"):
                gui=ui.Builder(win)
                gui.events.put(("rows",[dict(Name="ABC.iso",Bytes=12,Layout="XISO",Status="ok",Compatible=True)]))
                gui.poll()
                win.update()
                self.assertEqual(gui.chosen()["Name"],"ABC.iso")
                self.assertFalse(gui.build.instate(["disabled"]))
        finally:
            win.destroy()


if __name__=="__main__":
    unittest.main()
