"""Start's Android folder, using the SDK's normal touch and back navigation."""
from PySide6.QtCore import QProcess, QSize, QTimer
from PySide6.QtGui import QIcon
from PySide6.QtWidgets import QGridLayout, QPushButton, QWidget
import ztos
from catalogue import applications


class Folder(ztos.Page):
    def __init__(self, app):
        super().__init__('Android')
        self.app, self.entries, self.grid = app, None, None
        self.process = QProcess(self)
        self.process.setProgram('/usr/local/bin/ztos-waydroid-launch')
        self.process.setStandardOutputFile(QProcess.nullDevice())
        self.process.setStandardErrorFile(QProcess.nullDevice())
        self.process.finished.connect(self.finished)
        self.process.errorOccurred.connect(self.failed)
        self.deadline = QTimer(self)
        self.deadline.setSingleShot(True)
        self.deadline.timeout.connect(self.timed_out)
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.refresh)
        self.timer.start(5000)
        self.refresh()

    def refresh(self):
        entries = applications()
        if entries == self.entries or self.process.state() != QProcess.NotRunning:
            return
        self.entries = entries
        self.clear()
        self.section('APLICAȚII ANDROID')
        self.note = self.text('Alege o aplicație. Prima deschidere poate dura câteva secunde.', size=14)
        self.grid = QWidget()
        layout = QGridLayout(self.grid)
        layout.setContentsMargins(0, 8, 0, 8)
        layout.setSpacing(12)
        for index, (package, name, icon) in enumerate(entries):
            button = QPushButton(name)
            button.setMinimumHeight(112)
            button.setAccessibleName(name)
            if icon:
                button.setIcon(QIcon(icon))
                button.setIconSize(QSize(38, 38))
            button.clicked.connect(lambda checked=False, p=package: self.launch(p))
            layout.addWidget(button, index // 2, index % 2)
        self.add(self.grid)
        if not entries:
            self.note.setText('Nu sunt încă scurtături Android. Aplicațiile instalate în Waydroid apar aici automat.')

    def launch(self, package):
        if self.process.state() != QProcess.NotRunning or package not in {item[0] for item in self.entries}:
            return
        self.grid.setEnabled(False)
        self.note.setText('Se deschide aplicația…')
        self.process.setArguments([package])
        self.process.start()
        self.deadline.start(180000)

    def finished(self, code, status):
        self.deadline.stop()
        self.grid.setEnabled(True)
        if code == 0 and status == QProcess.NormalExit:
            self.app.qt.quit()
        else:
            self.note.setText('Aplicația nu s-a deschis. Încearcă din nou.')

    def failed(self, error):
        self.deadline.stop()
        self.grid.setEnabled(True)
        self.note.setText('Waydroid nu este disponibil momentan. Încearcă din nou.')

    def timed_out(self):
        self.process.kill()
        self.note.setText('Pornirea a durat prea mult. Încearcă din nou.')


if __name__ == '__main__':
    app = ztos.App()
    raise SystemExit(app.run(Folder(app)))
