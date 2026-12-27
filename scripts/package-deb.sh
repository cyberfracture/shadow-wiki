#!/bin/sh

set -eu
export LC_ALL=C
umask 022

from_build=false
if [ "${1:-}" = --from-build ]; then
    from_build=true
    shift
fi
if [ "$#" -ne 3 ]; then
    echo "usage: package-deb.sh [--from-build] <version> <build-directory> <output-directory>" >&2
    exit 2
fi

version=${1#v}
printf '%s\n' "$version" | awk 'NR != 1 || $0 !~ /^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$/ { exit 1 }' || {
    echo "invalid release version: $version" >&2
    exit 2
}
deb_version=$(printf '%s' "$version" | sed 's/-/~/')
build_dir=$2
output_dir=$3

machine=$(uname -m)
case "$machine" in
    x86_64|amd64) arch=amd64; elf_machine=' 3e 00' ;;
    aarch64|arm64) arch=arm64; elf_machine=' b7 00' ;;
    *) echo "unsupported Debian architecture: $machine" >&2; exit 1 ;;
esac

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH= cd -- "$script_dir/.." && pwd)
mkdir -p -- "$output_dir"
output_dir=$(CDPATH= cd -- "$output_dir" && pwd)
output="$output_dir/shadow-wiki_${version}_${arch}.deb"
[ ! -d "$output" ] || { echo "package destination is a directory: $output" >&2; exit 1; }

if [ "$from_build" = false ]; then
    set --
    if [ -n "${SHADOWWIKI_NUSKI_ROOT:-}" ]; then
        set -- "-DSHADOWWIKI_NUSKI_ROOT=$SHADOWWIKI_NUSKI_ROOT"
    fi
    cmake -S "$repo_root" -B "$build_dir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DSHADOWWIKI_VERSION="$version" \
        -DSHADOWWIKI_TESTS=OFF "$@"
    cmake --build "$build_dir" --parallel
fi

work_dir=$(mktemp -d "$output_dir/.shadow-wiki-deb.XXXXXX")
trap 'rm -rf "$work_dir"' 0
trap 'exit 1' HUP INT TERM

payload="$work_dir/payload"
control_dir="$work_dir/DEBIAN"
mkdir -p "$payload" "$control_dir"
DESTDIR="$payload" cmake --install "$build_dir" --prefix /usr

bin="$payload/usr/bin/shadow-wiki"
[ -f "$bin" ] && [ -s "$bin" ] && [ -x "$bin" ] || { echo "missing executable: $bin" >&2; exit 1; }
if [ "$(od -An -tx1 -N4 "$bin")" = ' 7f 45 4c 46' ]; then
    if [ "$(od -An -tx1 -j4 -N2 "$bin")" != ' 02 01' ] || [ "$(od -An -tx1 -j18 -N2 "$bin")" != "$elf_machine" ]; then
        echo "shadow-wiki binary architecture does not match $arch" >&2
        exit 1
    fi
fi

desktop="$payload/usr/share/applications/com.cyberfracture.shadowwiki.desktop"
metadata="$payload/usr/share/metainfo/com.cyberfracture.shadowwiki.appdata.xml"
icon_png="$payload/usr/share/icons/hicolor/512x512/apps/com.cyberfracture.shadowwiki.png"
icon_svg="$payload/usr/share/icons/hicolor/scalable/apps/com.cyberfracture.shadowwiki.svg"
licenses="$payload/usr/share/licenses/shadow-wiki"
handbook="$payload/usr/share/shadow-wiki"

for file in "$desktop" "$metadata" "$icon_png" "$icon_svg" "$handbook/.shadow-wiki.json" \
    "$licenses/LICENSE" "$licenses/THIRD_PARTY.md" "$licenses/Unicode-3.0.txt" \
    "$licenses/md4c.txt" "$licenses/nlohmann-json.txt" "$licenses/LicenseRef-ShadowWiki-Commercial.txt"; do
    [ -f "$file" ] && [ -s "$file" ] || { echo "missing or empty staged file: $file" >&2; exit 1; }
done

if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$desktop"
fi
if command -v appstreamcli >/dev/null 2>&1; then
    appstreamcli validate --no-net "$metadata"
fi

# Debian policy expects /usr/share/doc/<pkg>/copyright.
mkdir -p "$payload/usr/share/doc/shadow-wiki"
cp "$licenses/LICENSE" "$payload/usr/share/doc/shadow-wiki/copyright"
cp "$licenses/THIRD_PARTY.md" "$payload/usr/share/doc/shadow-wiki/THIRD_PARTY.md"

installed_size=$(find "$payload/usr" -printf '%y %s\n' | awk '
    $1 == "f" || $1 == "l" { size += int(($2 + 1023) / 1024); next }
    { size++ }
    END { printf "%.0f\n", size }
')

cat > "$control_dir/control" <<EOF
Package: shadow-wiki
Version: $deb_version
Architecture: $arch
Maintainer: Cyber System Technologies LLC <licensing@cyberfracture.com>
Homepage: https://github.com/cyberfracture/shadow-wiki
Section: utils
Priority: optional
Installed-Size: $installed_size
Depends: libc6 (>= 2.35), libstdc++6 (>= 12), libgcc-s1
Recommends: fonts-dejavu-core, hicolor-icon-theme, libxkbcommon0, libxcb1 | libwayland-client0
Suggests: libvulkan1
Description: Native offline Markdown reader and desktop wiki
 Shadow Wiki turns any local folder of Markdown files into a searchable
 desktop wiki built with Nuski. Read offline, follow backlinks, check links
 from the command line, and jump straight to the right line in your editor.
EOF

cat > "$control_dir/postinst" <<'EOF'
#!/bin/sh
set -e
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -qt /usr/share/icons/hicolor || true
fi
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
EOF
chmod 755 "$control_dir/postinst"
cp "$control_dir/postinst" "$control_dir/postrm"
chmod 755 "$control_dir/postrm"

candidate="$work_dir/shadow-wiki_${version}_${arch}.deb"
if command -v dpkg-deb >/dev/null 2>&1; then
    mv "$control_dir" "$payload/DEBIAN"
    dpkg-deb -Zxz --root-owner-group --build "$payload" "$candidate" >&2
    dpkg-deb --info "$candidate" >/dev/null
    dpkg-deb --contents "$candidate" >/dev/null
else
    (
        CDPATH= cd -- "$work_dir"
        printf '2.0\n' > debian-binary
        tar --owner=0 --group=0 --numeric-owner -cJf control.tar.xz -C "$control_dir" .
        tar --owner=0 --group=0 --numeric-owner -cJf data.tar.xz -C "$payload" .
        ar rc "$candidate" debian-binary control.tar.xz data.tar.xz
    )
fi

mv -f "$candidate" "$output"
echo "Created $output"
