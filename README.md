# Plasma Unhold

Stop Qt and KDE Plasma menus from triggering an item when you **hold** the
mouse button, drag and let go.

On Plasma, right-pressing a taskbar entry opens its menu immediately. If you
keep the button down, slide over "Close All" and release, every window of that
app is closed. Qt considers this press-drag-release gesture a feature. There
is no setting to turn it off, and Plasma's own settings can't change it
because the behaviour lives in Qt.

Unhold is a tiny Qt widget style that **wraps the style you already use**
(Breeze, Klassy, Kvantum, Darkly, ...) and changes one thing: a popup ignores a
mouse release unless the button was also **pressed inside that popup**. The
menu stays open after you let go, and you click the item you actually want.

Everything visual is handed to your style through `QProxyStyle`, so apps look
exactly the same.

## What it covers

- Plasma itself: taskbar, panel, desktop and system-tray menus
- Qt Widgets apps: Dolphin, Kate, Konsole, System Settings, ...
- Apps with self-drawn popups, as long as they use the system Qt (e.g. Arch's
  `telegram-desktop`)

What still works as before:

- Right-click, let go, then click an item.
- Press on an item, slide to another item in the same menu, release.
- Keyboard navigation, hover-to-open submenus.

What changes: any press-drag-release that **starts outside** the popup needs a
separate click. That includes context menus, menu bars (press "File", drag,
release), toolbar drop-downs and combo-box lists.

### Bonus: Plasma's "needs two right-clicks" bug

Since Qt 6.8, when a Qt Quick window such as the panel opens a menu on mouse
press, Qt sends the matching release to the menu. The task manager's
`TapHandler` never sees it, stays "pressed", and ignores the next right-click
(KDE bugs [502721](https://bugs.kde.org/show_bug.cgi?id=502721) and
[511826](https://bugs.kde.org/show_bug.cgi?id=511826); this happens without
Unhold too). Unhold notices when a Qt Quick window's release went to a popup
and cleans up afterwards, without the cleanup counting as a click:

- an exclusive grabber (e.g. `MouseArea`) has its grab dropped and reports
  "canceled";
- passive grabbers (e.g. `TapHandler`) get the missed release far outside the
  window, so they un-press without a tap.

## Install

### Arch Linux: prebuilt package

Download `plasma-unhold-*.pkg.tar.zst` from the
[latest release](https://github.com/OleksanderSalamatov/Plasma-Unhold/releases/latest)
and install it:

```sh
sudo pacman -U plasma-unhold-*.pkg.tar.zst
```

Each release is built against Arch's `qt6-base` at the time of release (the
release notes say which version). It works with that Qt or newer, so update
your system first if it's behind. The package isn't signed; `SHA256SUMS` in
the release lists its checksum.

### Arch Linux: build from source

```sh
git clone https://github.com/OleksanderSalamatov/Plasma-Unhold.git
cd Plasma-Unhold
makepkg -si
```

This installs `/usr/lib/qt6/plugins/styles/unholdstyle.so` (style key
`Unhold`) and the `unhold-ctl` helper.

### Other distributions

You need Qt 6 development files (`qt6-base-dev`, `qt6-qtbase-devel`, ...) and
CMake:

```sh
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

Rebuild after a major Qt upgrade if apps stop loading the style.

## Enable

```sh
unhold-ctl enable
```

This reads your current widget style from `kdeglobals` (`[KDE] widgetStyle`),
saves it as the base in `~/.config/unholdrc`, switches the desktop to
`Unhold`, tells running apps to reload their style, and restarts
`plasmashell`. Apps that don't switch live pick it up when restarted (or log
out and back in).

```sh
unhold-ctl status           # enabled? which style is wrapped?
unhold-ctl set-base NAME    # wrap a different style
unhold-ctl styles           # list installed style plugins
unhold-ctl disable          # restore the style that was wrapped
```

Try it in one app first:

```sh
UNHOLD_BASE_STYLE=Breeze dolphin -style Unhold
```

### Base style lookup

1. `$UNHOLD_BASE_STYLE`
2. `BaseStyle=` in `~/.config/unholdrc`
3. Breeze, then Fusion

Unhold never wraps itself. An unknown name falls through to the next option
with a warning on stderr.

### Global themes

Applying a global theme (Colors & Themes → Global Theme) sets the Application
Style back to whatever the theme specifies, which turns Unhold off. Run
`unhold-ctl enable` again afterwards. For a theme of your own, you can set
`widgetStyle=Unhold` in its `contents/defaults` file under
`~/.local/share/plasma/look-and-feel/`.

### qt6ct

With `QT_QPA_PLATFORMTHEME=qt6ct` the style comes from qt6ct, not
`kdeglobals`. Run `unhold-ctl set-base <your style>`, then choose `Unhold` in
qt6ct.

## Uninstall

```sh
unhold-ctl disable
sudo pacman -R plasma-unhold
```

If the plugin is removed while still selected, Qt falls back to its default
style, so nothing breaks.

## Limitations

- **Qt Quick / Kirigami menus** (QML `Menu` in apps like Discover) are drawn
  without QWidget popups and aren't covered.
- **GTK apps** have their own menu code.
- **Firefox**: set `ui.context_menus.after_mouseup` to `true` in
  `about:config` (menus then open on release, so a hold-drag can't pick
  anything).
- **Flatpak apps and apps with a bundled Qt** (e.g. Telegram from
  telegram.org or Flathub) don't load system Qt plugins.
- **Apps that force their own style** (e.g. some set Fusion).
- Styles that check `qobject_cast<TheirStyle*>(widget->style())` internally
  see the wrapper and may lose a feature. Styles that are themselves built as
  a `QProxyStyle` don't nest cleanly
  ([QTBUG-85556](https://bugreports.qt.io/browse/QTBUG-85556)). Compare
  `UNHOLD_BASE_STYLE=X app -style Unhold` against `app -style X` if something
  looks off.
- After a swallowed release, a highlighted QMenu item may look "pressed" until
  the next click (QMenu's internal mouse-down state isn't cleared). It doesn't
  affect behaviour.

## How it works

`UnholdStyle` is a `QProxyStyle` around your normal style. When Qt applies it
to the application, it installs one application-wide event filter:

- On each press it records which `Qt::Popup` window, if any, is under the
  cursor. It decides by geometry, because while a popup is open Qt routes
  every mouse event to it.
- On each release over a popup, it lets the release through only if the press
  was in that same popup. Otherwise the release is dropped before any widget
  sees it.
- At window level, it remembers when a Qt Quick window received a press. If
  the matching release was then delivered to a popup, it repairs the Quick
  window's grab state (see above).

## Debugging

```sh
systemctl --user stop plasma-plasmashell.service
QT_LOGGING_RULES="unhold.debug=true" plasmashell 2>&1 | grep unhold
# reproduce, Ctrl+C, then:
systemctl --user start plasma-plasmashell.service
```

This logs every swallowed release and every press-state repair.

## Tests

```sh
cmake -S . -B build-test -DBUILD_TESTING=ON
cmake --build build-test
ctest --test-dir build-test --output-on-failure
```

- `menutest` (C++): QMenu and a Telegram-like custom popup, each run with
  Fusion (shows the problem) and with Unhold (blocks it), plus base-style
  selection.
- `quick_popup_test` (Python): the Plasma task-manager flow on a real
  `QQuickWindow`, checking that every right-click opens the menu and that no
  stray clicks fire. It runs only if PySide6 for the same Qt is installed
  (`pacman -S pyside6`).

Both run headless (`QT_QPA_PLATFORM=offscreen`). CI runs them on Arch Linux
weekly, to catch breakage from new Qt releases.

## Releasing

Bump `pkgver` in `PKGBUILD` (and `VERSION` in `CMakeLists.txt`), commit, then
push a matching tag:

```sh
git tag v0.4.0
git push origin v0.4.0
```

The Release workflow checks that the tag matches `pkgver`, runs the tests,
builds the package on current Arch and publishes it with `SHA256SUMS`.

## AI disclosure

Most of the code, tests, packaging and documentation in this repository were
written by an AI assistant (Claude, by Anthropic) in conversation with the
maintainer. The maintainer set the requirements, reported bugs and tested the
results on their own KDE Plasma 6 (Wayland) desktop, but has not reviewed the
code line by line. The investigation and fix for the taskbar "two right-clicks"
bug were AI-assisted too.

The automated tests were also AI-written. They run headless with simulated
input and don't replace testing on a real session. Review the code before
relying on it, and please report problems in Issues.

## License

[MIT](LICENSE)
