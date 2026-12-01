#!/usr/bin/env python3
"""Plasma task-manager flow on real Qt (needs PySide6 >= 6.8).

A Qt Quick window opens a QMenu on right-press, the way plasma-desktop's
Task.qml does:
    TapHandler { acceptedButtons: Qt.RightButton
                 onPressedChanged: if (pressed) contextMenuTimer.start() }
Since Qt 6.8 the matching release goes to the popup, so the TapHandler stays
pressed and the next right-click opens nothing (KDE bugs 502721, 511826).
Unhold repairs that. Events go through QWindowSystemInterface (QTest on a
QWindow), i.e. the same path as real input.

Run from the build dir:
  QT_QPA_PLATFORM=offscreen QT_PLUGIN_PATH=$PWD/plugins python3 ../tests/quick_popup_test.py
"""
import sys

from PySide6.QtCore import QObject, QPoint, Qt, Slot
from PySide6.QtQml import QQmlComponent
from PySide6.QtQuick import QQuickView
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QMenu, QStyleFactory

QML_TAPHANDLER = b"""
import QtQuick
Rectangle {
    width: 400; height: 60
    property alias held: tap.pressed
    property int clicks: 0
    TapHandler {
        id: tap
        acceptedButtons: Qt.RightButton
        onPressedChanged: if (pressed) timer.start()
        onTapped: clicks++
    }
    Timer { id: timer; interval: 0; onTriggered: opener.open() }
}
"""

QML_MOUSEAREA = b"""
import QtQuick
Rectangle {
    width: 400; height: 60
    property alias held: area.pressed
    property int clicks: 0
    MouseArea {
        id: area
        anchors.fill: parent
        acceptedButtons: Qt.RightButton
        onPressed: timer.start()
        onClicked: clicks++
    }
    Timer { id: timer; interval: 0; onTriggered: opener.open() }
}
"""


QML_PLAIN = b"""
import QtQuick
Rectangle {
    width: 400; height: 60
    property bool held: false
    property int clicks: 0
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: clicks++ }
}
"""


class Opener(QObject):
    def __init__(self, view, offset):
        super().__init__()
        self.view, self.offset, self.opened, self.menu = view, offset, 0, None

    @Slot()
    def open(self):
        self.opened += 1
        self.menu = QMenu()
        for t in ("Close", "Close All", "Pin"):
            self.menu.addAction(t)
        self.menu.popup(self.view.mapToGlobal(QPoint(50, 30)) + self.offset)


def run(style, qml, offset):
    QApplication.setStyle(QStyleFactory.create(style))
    view = QQuickView()
    opener = Opener(view, offset)
    view.rootContext().setContextProperty("opener", opener)
    view.setPosition(100, 100)
    comp = QQmlComponent(view.engine())
    comp.setData(qml, "inline.qml")
    root = comp.create(view.rootContext())
    view.setContent(comp.url(), comp, root)
    view.show()
    QTest.qWait(50)
    p, results = QPoint(50, 30), []
    for _ in range(4):
        before = opener.opened
        QTest.mousePress(view, Qt.RightButton, Qt.NoModifier, p)
        QTest.qWait(30)
        QTest.mouseRelease(view, Qt.RightButton, Qt.NoModifier, p)
        QTest.qWait(30)
        results.append(opener.opened > before)
        if opener.menu and opener.menu.isVisible():
            opener.menu.hide()
        QTest.qWait(20)
    held, clicks = root.property("held"), root.property("clicks")
    view.close()
    QTest.qWait(20)
    return results, held, clicks


def main():
    app = QApplication(sys.argv)  # noqa: F841
    failures = 0
    cases = [("TapHandler", QML_TAPHANDLER), ("MouseArea", QML_MOUSEAREA)]
    offsets = [("menu away from cursor", QPoint(0, 200)), ("menu under cursor", QPoint(2, 2))]
    for style in ("Fusion", "Unhold"):
        for cname, qml in cases:
            for oname, off in offsets:
                opened, held, clicks = run(style, qml, off)
                every = all(opened)
                if style == "Unhold":
                    ok = every and not held and clicks == 0
                    failures += not ok
                    tag = "PASS" if ok else "FAIL"
                else:
                    tag = "info"
                print(f"  [{style}] {tag} {cname:10} {oname:22} menus opened: "
                      f"{sum(opened)}/{len(opened)}, stuck: {held}, stray clicks: {clicks}")
    for style in ("Fusion", "Unhold"):  # no popup involved: clicks must still count
        opened, held, clicks = run(style, QML_PLAIN, QPoint())
        ok = clicks == 4 and not any(opened)
        failures += not ok
        print(f"  [{style}] {'PASS' if ok else 'FAIL'} plain click, no menu       clicks: {clicks}/4")
    print(f"{failures} FAILED" if failures else "all passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
