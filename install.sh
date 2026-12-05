#!/bin/sh
# FastDoc kurulum betiği (kullanıcı seviyesinde; yalnızca eksik paketler için sudo).
#
# Uzaktan:  curl -fsSL https://raw.githubusercontent.com/barlasardic/fastdoc/main/install.sh | sh
# Yerelden: ./install.sh        (depo klasöründen çalıştırılırsa oradaki kaynağı kullanır)
#
# Seçenekler (uzaktan kullanımda:  ... | sh -s -- <seçenekler>):
#   --default   FastDoc'u varsayılan PDF uygulaması yap
#   --python    C++ sürümü yerine eski Python sürümünü kur (karşılaştırma / geri dönüş)
set -eu

REPO="${FASTDOC_REPO:-barlasardic/fastdoc}"   # GitHub "kullanici/repo"
BRANCH="${FASTDOC_BRANCH:-main}"
RAW="${FASTDOC_RAW:-https://raw.githubusercontent.com/$REPO/$BRANCH}"
TARBALL="${FASTDOC_TARBALL:-https://codeload.github.com/$REPO/tar.gz/refs/heads/$BRANCH}"

BIN_DIR="$HOME/.local/bin"
APP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/scalable/apps"

SET_DEFAULT=0
MODE=cpp
for arg in "$@"; do
    case "$arg" in
        --default) SET_DEFAULT=1 ;;
        --python)  MODE=python ;;
        *) echo "Bilinmeyen seçenek: $arg (geçerli: --default, --python)" >&2; exit 2 ;;
    esac
done

say() { printf '==> %s\n' "$*"; }

apt_install() {
    if command -v apt-get >/dev/null 2>&1; then
        say "Paketler kuruluyor (sudo şifresi istenebilir): $*"
        sudo apt-get install -y "$@"
    else
        echo "apt-get yok. Şunları elle kur: $*" >&2
        exit 1
    fi
}

# Betik bir dosyadan çalıştırıldıysa ve yanında kaynak varsa onu kullan.
SRC_DIR=""
if [ -f "$0" ]; then SRC_DIR="$(cd "$(dirname "$0")" && pwd)"; fi

fetch() {  # fetch <repo-içi-yol> <hedef>
    if [ -n "$SRC_DIR" ] && [ -f "$SRC_DIR/$1" ]; then
        cp "$SRC_DIR/$1" "$2"
    else
        say "İndiriliyor: $RAW/$1"
        curl -fsSL "$RAW/$1" -o "$2"
    fi
}

mkdir -p "$BIN_DIR" "$APP_DIR" "$ICON_DIR"

if [ "$MODE" = python ]; then
    # --- Eski Python sürümü (GTK3 + Poppler) ---
    have_py_deps() {
        /usr/bin/python3 - <<'EOF' >/dev/null 2>&1
import gi
gi.require_version("Gtk", "3.0")
gi.require_version("Poppler", "0.18")
from gi.repository import Gtk, Poppler
gi.require_foreign("cairo")
EOF
    }
    if [ "${FASTDOC_SKIP_DEPS:-0}" != "1" ] && ! have_py_deps; then
        apt_install python3-gi python3-gi-cairo gir1.2-gtk-3.0 gir1.2-poppler-0.18
        have_py_deps || { echo "Bağımlılıklar kurulamadı." >&2; exit 1; }
    fi
    fetch fastdoc.py "$BIN_DIR/fastdoc.tmp"
    fetch assets/logo.svg "$ICON_DIR/fastdoc.svg"
    chmod +x "$BIN_DIR/fastdoc.tmp"
    CATEGORIES="Office;Viewer;GTK;"
else
    # --- C++ sürümü: kaynaktan derlenir (Qt 6 Widgets + poppler-qt6) ---
    BUILD_PKGS="build-essential cmake pkg-config qt6-base-dev libpoppler-qt6-dev"
    INSTALLED=0
    # shellcheck disable=SC2086
    if [ "${FASTDOC_SKIP_DEPS:-0}" != "1" ] && ! dpkg -s $BUILD_PKGS >/dev/null 2>&1; then
        apt_install $BUILD_PKGS
        INSTALLED=1
    fi

    TMP="$(mktemp -d)"
    trap 'rm -rf "$TMP"' EXIT INT TERM
    if [ -n "$SRC_DIR" ] && [ -f "$SRC_DIR/CMakeLists.txt" ] && [ -d "$SRC_DIR/src" ]; then
        SRC="$SRC_DIR"
    else
        say "Kaynak indiriliyor: $TARBALL"
        curl -fsSL "$TARBALL" | tar -xz -C "$TMP"
        SRC="$(find "$TMP" -mindepth 1 -maxdepth 1 -type d | head -n 1)"
    fi

    say "Derleniyor (Qt 6, Release)..."
    if ! { cmake -S "$SRC" -B "$TMP/build" -DCMAKE_BUILD_TYPE=Release >/dev/null &&
           cmake --build "$TMP/build" -j "$(nproc 2>/dev/null || echo 2)"; }; then
        echo "Derleme başarısız; mevcut kurulum değiştirilmedi." >&2
        exit 1
    fi
    cp "$TMP/build/fastdoc" "$BIN_DIR/fastdoc.tmp"
    command -v strip >/dev/null 2>&1 && strip "$BIN_DIR/fastdoc.tmp" || true
    cp "$SRC/assets/logo.svg" "$ICON_DIR/fastdoc.svg"

    # Derleme paketleri sonradan kaldırılsa da çalışma zamanı kütüphaneleri kalsın.
    if [ "$INSTALLED" = 1 ] && command -v apt-mark >/dev/null 2>&1; then
        RUNTIME="$(ldd "$BIN_DIR/fastdoc.tmp" | awk '/libQt|libpoppler/ {print $1}' |
            while read -r lib; do dpkg -S "*/$lib" 2>/dev/null | cut -d: -f1; done | sort -u | tr '\n' ' ')"
        # shellcheck disable=SC2086
        [ -n "$RUNTIME" ] && sudo apt-mark manual $RUNTIME >/dev/null || true
    fi
    CATEGORIES="Office;Viewer;Qt;"
fi

mv "$BIN_DIR/fastdoc.tmp" "$BIN_DIR/fastdoc"      # çalışan kopyayı bozmadan değiştir

# Masaüstü girişi ("Birlikte aç" listesine PDF uygulaması olarak ekler)
cat > "$APP_DIR/fastdoc.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=FastDoc
GenericName=PDF Görüntüleyici
Comment=Çok hafif PDF görüntüleyici
Exec=$BIN_DIR/fastdoc %f
Icon=fastdoc
Terminal=false
Categories=$CATEGORIES
MimeType=application/pdf;
StartupNotify=true
EOF

command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$APP_DIR" >/dev/null 2>&1 || true
command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -q -t "$HOME/.local/share/icons/hicolor" >/dev/null 2>&1 || true

# Varsayılan PDF uygulaması: yalnızca istenirse
if [ "$SET_DEFAULT" = "1" ]; then
    xdg-mime default fastdoc.desktop application/pdf
    say "Varsayılan PDF uygulaması: $(xdg-mime query default application/pdf)"
else
    say "Varsayılan PDF uygulaması DEĞİŞTİRİLMEDİ. İstersen: fastdoc --set-default"
fi

case ":$PATH:" in
    *":$BIN_DIR:"*) ;;
    *) say "Not: $BIN_DIR PATH'te değil; terminalden 'fastdoc' için oturumu yeniden aç." ;;
esac

say "Kuruldu ($("$BIN_DIR/fastdoc" --version 2>/dev/null || echo FastDoc)). Uygulama menüsünden aç ya da: fastdoc dosya.pdf"
