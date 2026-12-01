# Builds from this checkout: run `makepkg -si` in the repository root.
pkgname=plasma-unhold
pkgver=0.4.0
pkgrel=1
pkgdesc="Qt style wrapper that stops menus from triggering items on press-drag-release, and fixes Plasma's two-right-click taskbar bug"
arch=('x86_64')
url="https://github.com/OleksanderSalamatov/Plasma-Unhold"
license=('MIT')
depends=('qt6-base')
optdepends=('kconfig: unhold-ctl enable/disable (kreadconfig6/kwriteconfig6)')
makedepends=('cmake')
options=('!debug')
provides=('plasma-rmb-unhold')
conflicts=('plasma-rmb-unhold' 'breeze-unhold')
replaces=('plasma-rmb-unhold' 'breeze-unhold')

build() {
  cmake --fresh -S "$startdir" -B build \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DCMAKE_BUILD_TYPE=Release
  cmake --build build
}

package() {
  DESTDIR="$pkgdir" cmake --install build
  install -Dm644 "$startdir/LICENSE" "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
}
