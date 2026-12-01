// SPDX-License-Identifier: MIT
// Offscreen behaviour test. Runs each scenario with the stock style (control,
// should show the unwanted behaviour) and with Unhold, then checks which
// base style Unhold picks.

#include <QApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QStyleFactory>
#include <QProxyStyle>
#include <QTemporaryDir>
#include <QTest>
#include <QFile>
#include <cstdio>

static void send(QMenu &m, QEvent::Type t, QPoint local, Qt::MouseButton b, Qt::MouseButtons bs)
{
    const QPointF g = m.mapToGlobal(QPointF(local));
    QMouseEvent e(t, QPointF(local), QPointF(local), g, b, bs, Qt::NoModifier);
    QApplication::sendEvent(&m, &e);
}

struct Fixture {
    QMenu menu;
    QAction *a1, *a2;
    int fired1 = 0, fired2 = 0;
    Fixture()
    {
        a1 = menu.addAction(QStringLiteral("Close"));
        a2 = menu.addAction(QStringLiteral("Close All"));
        QObject::connect(a1, &QAction::triggered, [this] { ++fired1; });
        QObject::connect(a2, &QAction::triggered, [this] { ++fired2; });
        menu.popup(QPoint(200, 200));
        QTest::qWait(50);
    }
    QPoint c(QAction *a) { return menu.actionGeometry(a).center(); }
    // Hold RMB from where the menu opened and drag onto `a`.
    void dragTo(QAction *a, Qt::MouseButtons held)
    {
        const QPoint from(1, 1), to = c(a);
        for (int i = 1; i <= 10; ++i)
            send(menu, QEvent::MouseMove, from + (to - from) * i / 10, Qt::NoButton, held);
    }
    void hover(QAction *a)
    {
        for (int i = 0; i < 10; ++i)
            send(menu, QEvent::MouseMove, c(a) + QPoint(i % 3, 0), Qt::NoButton, Qt::NoButton);
    }
    void click(QAction *a)
    {
        send(menu, QEvent::MouseButtonPress, c(a), Qt::LeftButton, Qt::LeftButton);
        send(menu, QEvent::MouseButtonRelease, c(a), Qt::LeftButton, Qt::NoButton);
    }
};

// Mimics Telegram's lib_ui menu: a plain Qt::Popup window whose item
// triggers on any mouse release (lib_ui does this for RMB on Linux).
struct FakeItem : QWidget {
    int fired = 0;
    using QWidget::QWidget;
    void mouseReleaseEvent(QMouseEvent *) override { ++fired; }
};
struct CustomPopup {
    QWidget popup{nullptr, Qt::Popup};
    FakeItem *item = new FakeItem(&popup);
    CustomPopup()
    {
        popup.resize(150, 60);
        item->setGeometry(0, 20, 150, 20);
        popup.move(400, 400);
        popup.show();
        QTest::qWait(50);
    }
    void sendItem(QEvent::Type t, Qt::MouseButton b, Qt::MouseButtons bs)
    {
        const QPoint local(75, 10);
        QMouseEvent e(t, QPointF(local), QPointF(local), QPointF(item->mapToGlobal(local)), b, bs, Qt::NoModifier);
        QApplication::sendEvent(item, &e);
    }
};

static int failures = 0;
static void check(const char *style, const char *name, bool ok)
{
    std::printf("  [%s] %-6s %s\n", style, ok ? "PASS" : "FAIL", name);
    if (!ok)
        ++failures;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    for (const char *style : {"Fusion", "Unhold"}) {
        QStyle *s = QStyleFactory::create(QString::fromLatin1(style));
        if (!s) {
            std::printf("style %s not found\n", style);
            return 2;
        }
        QApplication::setStyle(s);
        const bool ours = qstrcmp(style, "Unhold") == 0;
        std::printf("%s\n", style);

        { // 1. press outside (taskbar), drag, release on item
            Fixture f;
            f.dragTo(f.a2, Qt::RightButton);
            send(f.menu, QEvent::MouseButtonRelease, f.c(f.a2), Qt::RightButton, Qt::NoButton);
            QTest::qWait(10);
            check(style, ours ? "hold-drag-release does nothing" : "hold-drag-release fires (bug reproduced)",
                  ours ? (f.fired2 == 0 && f.menu.isVisible()) : f.fired2 == 1);
        }
        { // 2. after the swallowed release, a normal click still works
            Fixture f;
            f.dragTo(f.a2, Qt::RightButton);
            send(f.menu, QEvent::MouseButtonRelease, f.c(f.a2), Qt::RightButton, Qt::NoButton);
            if (f.menu.isVisible()) {
                f.hover(f.a1);
                f.click(f.a1);
            }
            QTest::qWait(10);
            if (ours)
                check(style, "then clicking another item works", f.fired1 == 1 && f.fired2 == 0);
        }
        { // 3. quick right click (no movement), then click an item
            Fixture f;
            send(f.menu, QEvent::MouseButtonRelease, QPoint(1, 1), Qt::RightButton, Qt::NoButton);
            f.hover(f.a1);
            f.click(f.a1);
            QTest::qWait(10);
            check(style, "quick click, then click item works", f.fired1 == 1 && f.fired2 == 0);
        }
        { // 4. press inside on one item, drag to another inside, release
            Fixture f;
            f.hover(f.a1);
            send(f.menu, QEvent::MouseButtonPress, f.c(f.a1), Qt::LeftButton, Qt::LeftButton);
            for (int i = 0; i < 8; ++i)
                send(f.menu, QEvent::MouseMove, f.c(f.a2) + QPoint(i, 0), Qt::NoButton, Qt::LeftButton);
            send(f.menu, QEvent::MouseButtonRelease, f.c(f.a2), Qt::LeftButton, Qt::NoButton);
            QTest::qWait(10);
            check(style, "press+drag inside one menu still selects", f.fired2 == 1);
        }
        { // 5. custom (non-QMenu) popup, Telegram style
            CustomPopup p;
            p.sendItem(QEvent::MouseButtonRelease, Qt::RightButton, Qt::NoButton);
            check(style, ours ? "custom popup: hold-release ignored" : "custom popup: hold-release fires (bug reproduced)",
                  ours ? p.item->fired == 0 : p.item->fired == 1);
            const int before = p.item->fired;
            p.sendItem(QEvent::MouseButtonPress, Qt::RightButton, Qt::RightButton);
            p.sendItem(QEvent::MouseButtonRelease, Qt::RightButton, Qt::NoButton);
            check(style, "custom popup: real click still fires", p.item->fired == before + 1);
        }
    }

    // Base style selection
    std::printf("Base style selection\n");
    QTemporaryDir cfg;
    qputenv("XDG_CONFIG_HOME", cfg.path().toUtf8());
    auto writeRc = [&](const char *base) {
        QFile f(cfg.path() + QStringLiteral("/unholdrc"));
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write(QByteArray("[General]\nBaseStyle=") + base + "\n");
    };
    auto baseOf = [] {
        QStyle *s = QStyleFactory::create(QStringLiteral("Unhold"));
        auto *p = qobject_cast<QProxyStyle *>(s);
        const QString n = (p && p->baseStyle()) ? p->baseStyle()->name().toLower() : QStringLiteral("<none>");
        delete s;
        return n;
    };
    writeRc("Windows");
    check("base", "wraps style from ~/.config/unholdrc", baseOf() == QLatin1String("windows"));
    qputenv("UNHOLD_BASE_STYLE", "Fusion");
    check("base", "UNHOLD_BASE_STYLE overrides config", baseOf() == QLatin1String("fusion"));
    qunsetenv("UNHOLD_BASE_STYLE");
    writeRc("unhold");
    check("base", "refuses to wrap itself, falls back", baseOf() == QLatin1String("fusion"));
    writeRc("NoSuchStyle");
    check("base", "unknown style falls back", baseOf() == QLatin1String("fusion"));

    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
