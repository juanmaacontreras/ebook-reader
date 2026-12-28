#!/usr/bin/env python3
"""The simulated Kobo in a window, to try the interface with the mouse. Needs PySide6.   window.py [ID] [KEY=VALUE…]   (the keys of kobo.py new)"""
import os, re, sys, threading, time
from PySide6.QtCore import QObject, QRectF, Qt, QTimer, Signal
from PySide6.QtGui import QColor, QFont, QImage, QPainter, QPainterPath, QPen
from PySide6.QtWidgets import QApplication, QWidget
import kobo
from kobo import H, W
BASE, CARD, RAISED, TEXT, CAPTION, ACCENT = '#19191B', '#27272A', '#3E3E40', '#CDCED0', '#9D9EA0', '#BDBEC0'      # ~/projects/estilo
AHEAD = [(1, 12), (2, 3), (3, 2), (3, 20), (4, 1)]                       # where the phone goes in "Luz y ondas", each time


class Person(QObject):
    """What somebody does with the Kobo, and with the phone. All of it waits, so it runs apart."""
    told = Signal(str); state = Signal(str)
    def __init__(s, id, env): super().__init__(); s.k = kobo.Kobo(id); s.env = env; s.asleep = False; s.going = 0
    def do(s, f, *a): threading.Thread(target=f, args=a, daemon=True).start()
    def on(s, fresh):
        s.state.emit('Encendiendo…'); getattr(s.k, 'new' if fresh else 'start')(s.env); s.k.still(20); s.asleep = False; s.state.emit('')
    def press(s): s.k.power(); s.asleep = not s.asleep
    def phone(s):
        if not s.asleep: s.press(); time.sleep(2)
        section, sentence = AHEAD[s.going % len(AHEAD)]; s.going += 1
        for what, at in (('place', sentence), ('mark', sentence + 1)): s.k.atril(what, {'book': 'luz', 'section': section, 'sentence': at})
        s.told.emit('Leíste «Luz y ondas» en el celular y resaltaste una frase. Encendé el Kobo.')


class Window(QWidget):
    def __init__(s, id, env):
        super().__init__(); s.setWindowTitle('Kobo de prueba'); s.setMouseTracking(True); s.resize(1240, 1300); s.setMinimumSize(700, 640)
        s.p = Person(id, env); s.p.told.connect(s.tell); s.p.state.connect(s.status); s.note = ''; s.wait = 'Encendiendo…'; s.last = b''; s.shown = QImage(); s.scaled = None
        s.over = -1; s.touching = s.plugged = False; s.seen = s.beat = 0; s.when = s.spun = 0.; s.svg = {}; s.t = QTimer(s); s.t.timeout.connect(s.look); s.t.start(45); s.p.do(s.p.on, True)
    def tell(s, t): s.note = t; s.update()
    def status(s, t): s.wait = t; s.last = b''; s.seen = len(s.p.k.text('nickel.log')); s.update()

    def look(s):
        try: b = open(f'{s.p.k.at}/fb0.raw', 'rb').read()
        except OSError: return
        if len(b) == W * H * 4 and b != s.last: s.last = b; s.shown = QImage(b, W, H, W * 4, QImage.Format_RGB32).convertToFormat(QImage.Format_Grayscale8); s.scaled = None; s.update()
        s.beat += 1
        if not s.wait and s.beat % 12 == 0:                             # it asked to start again: a change of interface, or a new version
            log = s.p.k.text('nickel.log')
            if 'reboot' in log[s.seen:]: s.seen = len(log); s.wait = 'Encendiendo…'; s.update(); s.p.do(s.p.on, False)

    # --- where things are
    def places(s):
        side, pad, edge, foot = 330 if s.width() > 880 else 0, 26, .042, .10; room = QRectF(pad, pad, s.width() - side - 2 * pad, s.height() - 2 * pad)      # its frame, as parts of the panel's width
        k = min(room.width() / (W * (1 + 2 * edge)), room.height() / (H + W * (edge + foot))); w, h = W * k, H * k; bw, bh = w * (1 + 2 * edge), h + w * (edge + foot)
        body = QRectF(room.x() + (room.width() - bw) / 2, room.y() + (room.height() - bh) / 2, bw, bh); return body, QRectF(body.x() + w * edge, body.y() + w * edge, w, h), k
    def options(s):
        return [('power', 'Botón de encendido', 'Lo duerme y lo despierta', lambda: s.p.do(s.p.press)), ('phone', 'Leer en el celular', 'El Kobo duerme, y allá avanza y resalta', lambda: s.p.do(s.p.phone)),
                ('usb', 'Desenchufar de la PC' if s.plugged else 'Enchufar a la PC', 'Con el cable', s.plug), ('undo', 'Empezar de nuevo', 'Como la primera vez', s.again)]
    def plug(s): s.plugged = not s.plugged; s.p.do(s.p.k.cable, 'plug add' if s.plugged else 'plug remove')
    def again(s): s.plugged = False; s.p.going = 0; s.wait = 'Encendiendo…'; s.p.do(s.p.on, True)
    def rows(s): n = len(s.options()); return [QRectF(s.width() - 334, (s.height() - n * 74) / 2 - 40 + i * 74, 308, 66) for i in range(n)] if s.width() > 880 else []

    # --- drawing
    def icon(s, name):
        """One of the interface's own drawings (Lucide), on its grid of 24."""
        if name not in s.svg:
            path = s.svg[name] = QPainterPath(); n = []; c = ''
            for t in re.search(r'\{"%s", "([^"]+)"' % name, open(f'{kobo.KOBO}/src/ui/icons.inc').read()).group(1).replace('Z', ' Z').split():
                if t == 'Z': path.closeSubpath(); continue
                if t[0] in 'MLC': c, n = t[0], [float(t[1:])]
                else: n.append(float(t))
                if len(n) == (6 if c == 'C' else 2): {'M': path.moveTo, 'L': path.lineTo, 'C': path.cubicTo}[c](*n); n = []
        return s.svg[name]
    def words(s, p, r, text, px, color, weight=QFont.Normal, how=Qt.AlignLeft | Qt.AlignVCenter): f = QFont('Adwaita Sans'); f.setPixelSize(px); f.setWeight(weight); p.setFont(f); p.setPen(QColor(color)); p.drawText(r, how, text)
    def paintEvent(s, _):
        p = QPainter(s); p.setRenderHints(QPainter.Antialiasing | QPainter.SmoothPixmapTransform); p.fillRect(s.rect(), QColor(BASE)); body, screen, k = s.places()
        p.setPen(QPen(QColor(RAISED), 1)); p.setBrush(QColor('#0D0E0F')); p.drawRoundedRect(body, 42 * k, 42 * k); dpr = s.devicePixelRatioF()
        if s.scaled is None and not s.shown.isNull(): s.scaled = s.shown.scaled((screen.size() * dpr).toSize(), Qt.IgnoreAspectRatio, Qt.SmoothTransformation); s.scaled.setDevicePixelRatio(dpr)
        if s.scaled is not None and not s.wait: p.drawImage(screen.topLeft(), s.scaled)
        else: p.fillRect(screen, QColor('#DADBDD')); s.words(p, screen, s.wait or 'Encendiendo…', 18, '#4C4D4F', QFont.DemiBold, Qt.AlignCenter)
        for i, (r, (icon, name, what, _f)) in enumerate(zip(s.rows(), s.options())):
            if i == s.over: p.setPen(Qt.NoPen); p.setBrush(QColor(CARD)); p.drawRoundedRect(r, 16, 16)
            p.save(); p.translate(r.x() + 18, r.center().y() - 11); p.scale(22 / 24, 22 / 24); p.setPen(QPen(QColor(ACCENT), 2, Qt.SolidLine, Qt.RoundCap, Qt.RoundJoin)); p.setBrush(Qt.NoBrush); p.drawPath(s.icon(icon)); p.restore()
            s.words(p, QRectF(r.x() + 58, r.y() + 13, r.width() - 60, 20), name, 16, TEXT, QFont.DemiBold); s.words(p, QRectF(r.x() + 58, r.y() + 35, r.width() - 60, 18), what, 13, CAPTION)
        if s.rows():
            r = s.rows()[-1]; help = 'El mouse es el dedo: un clic toca, apretado elige una palabra y arrastrar pasa de página. La rueda agranda una imagen.'
            s.words(p, QRectF(r.x() + 18, r.bottom() + 22, r.width() - 30, 150), s.note or help, 14, TEXT if s.note else CAPTION, how=Qt.AlignLeft | Qt.AlignTop | Qt.TextWordWrap)
    def resizeEvent(s, _): s.scaled = None

    # --- the finger
    def at(s, e): _, r, k = s.places(); q = e.position(); return (q.x() - r.x()) / k, (q.y() - r.y()) / k
    def inside(s, x, y): return not s.wait and 0 <= x < W and 0 <= y < H
    def finger(s, f, *a):
        try: f(*a)
        except OSError: pass                                            # it is off
    def mousePressEvent(s, e):
        if e.button() != Qt.LeftButton: return
        for r, o in zip(s.rows(), s.options()):
            if r.contains(e.position()):
                if not s.wait: s.note = ''; o[3]()
                s.update(); return
        if s.inside(*s.at(e)): s.touching = True; s.when = time.time(); s.finger(s.p.k.touch, *s.at(e))
    def mouseMoveEvent(s, e):
        if s.touching:
            if time.time() - s.when > .014: s.when = time.time(); s.finger(s.p.k.move, *s.at(e))
            return
        over = next((i for i, r in enumerate(s.rows()) if r.contains(e.position())), -1)
        if over != s.over: s.over = over; s.setCursor(Qt.PointingHandCursor if over >= 0 else Qt.ArrowCursor); s.update()
    def mouseReleaseEvent(s, _):
        if s.touching: s.touching = False; QTimer.singleShot(45, lambda: s.finger(s.p.k.lift))
    def wheelEvent(s, e):
        if time.time() - s.spun > .7 and s.inside(*s.at(e)): s.spun = time.time(); s.p.do(s.finger, s.p.k.pinch, *s.at(e), *((220, 560) if e.angleDelta().y() > 0 else (560, 220)))
    def closeEvent(s, e): s.t.stop(); s.hide(); s.p.k.stop(); e.accept(); QApplication.quit()


if __name__ == '__main__':
    a = sys.argv[1:]; id = a.pop(0) if a and '=' not in a[0] else 'window'; q = QApplication(sys.argv[:1]); q.setApplicationName('kobo-de-prueba'); q.setDesktopFileName('kobo-de-prueba')
    w = Window(id, ['HISTORY=1', *a]); w.show(); q.exec()
