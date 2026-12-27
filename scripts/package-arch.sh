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
    echo "usage: package-arch.sh [--from-build] <version> <build-directory> <output-directory>" >&2
    exit 2
fi

version=${1#v}
printf '%s\n' "$version" | awk 'NR != 1 || $0 !~ /^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$/ { exit 1 }' || {
    echo "invalid release version: $version" >&2
    exit 2
}
pkgver=$(printf '%s' "$version" | tr '-' '.')
build_dir=$2
output_dir=$3
machine=$(uname -m)
case "$machine" in
    x86_64|amd64) arch=x86_64 ;;
    aarch64|arm64) arch=aarch64 ;;
    *) echo "unsupported Linux architecture: $machine" >&2; exit 1 ;;
esac

builddate=${SOURCE_DATE_EPOCH:-}
if [ -z "$builddate" ]; then
    builddate=$(git log -1 --format=%ct 2>/dev/null || date -u +%s)
fi
case "$builddate" in
    ''|*[!0-9]*) echo "invalid build timestamp: $builddate" >&2; exit 2 ;;
esac

for tool in cmake bsdtar gzip zstd; do
    command -v "$tool" >/dev/null 2>&1 || { echo "$tool is required" >&2; exit 1; }
done
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH= cd -- "$script_dir/.." && pwd)
mkdir -p -- "$output_dir"
output_dir=$(CDPATH= cd -- "$output_dir" && pwd)
output="$output_dir/shadow-wiki-$pkgver-1-$arch.pkg.tar.zst"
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

work_dir=$(mktemp -d "$output_dir/.shadow-wiki-arch.XXXXXX")
trap 'rm -rf "$work_dir"' 0
trap 'exit 1' HUP INT TERM
stage="$work_dir/stage"
mkdir "$stage"
DESTDIR="$stage" cmake --install "$build_dir" --prefix /usr

bin="$stage/usr/bin/shadow-wiki"
[ -f "$bin" ] && [ -s "$bin" ] && [ -x "$bin" ] || {
    echo "missing or invalid executable: $bin" >&2
    exit 1
}

desktop="$stage/usr/share/applications/com.cyberfracture.shadowwiki.desktop"
metadata="$stage/usr/share/metainfo/com.cyberfracture.shadowwiki.appdata.xml"
icon_png="$stage/usr/share/icons/hicolor/512x512/apps/com.cyberfracture.shadowwiki.png"
icon_svg="$stage/usr/share/icons/hicolor/scalable/apps/com.cyberfracture.shadowwiki.svg"
licenses="$stage/usr/share/licenses/shadow-wiki"
handbook="$stage/usr/share/shadow-wiki"

for file in "$desktop" "$metadata" "$icon_png" "$icon_svg" "$handbook/.shadow-wiki.json" \
    "$licenses/LICENSE" "$licenses/THIRD_PARTY.md" "$licenses/Unicode-3.0.txt" \
    "$licenses/md4c.txt" "$licenses/nlohmann-json.txt" "$licenses/LicenseRef-ShadowWiki-Commercial.txt"; do
    [ -f "$file" ] && [ -s "$file" ] || { echo "missing or empty file: $file" >&2; exit 1; }
done

if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$desktop"
fi
if command -v appstreamcli >/dev/null 2>&1; then
    appstreamcli validate --no-net "$metadata"
fi
if command -v readelf >/dev/null 2>&1 && [ "$(od -An -N4 -tx1 "$bin" | tr -d '[:space:]')" = 7f454c46 ]; then
    readelf -d "$bin" > "$work_dir/dynamic"
    if grep -E '\(NEEDED\).*(libsystemd|libQt)' "$work_dir/dynamic" >&2; then
        echo "unexpected systemd or Qt dependency in shadow-wiki" >&2
        exit 1
    fi
fi

cd "$stage"
find usr -type f -exec wc -c {} + > "$work_dir/sizes"
size=$(awk '$2 ~ /^usr\// { bytes += $1 } END { printf "%.0f", bytes }' "$work_dir/sizes")
cat > .PKGINFO <<PKGINFO
pkgname = shadow-wiki
pkgbase = shadow-wiki
xdata = pkgtype=pkg
pkgver = $pkgver-1
pkgdesc = Turn a folder of Markdown into a searchable offline desktop wiki
url = https://github.com/cyberfracture/shadow-wiki
builddate = $builddate
packager = Cyber System Technologies LLC <licensing@cyberfracture.com>
size = $size
arch = $arch
license = GPL-3.0-only
depend = gcc-libs
depend = glibc
depend = hicolor-icon-theme
optdepend = ttf-dejavu: TrueType fonts for the desktop interface
optdepend = vulkan-icd-loader: Vulkan GPU rendering
optdepend = wayland: Wayland window support
optdepend = libxcb: X11 window support
optdepend = libxkbcommon: Keyboard layout support
PKGINFO

find usr -exec touch -h -d "@$builddate" {} + -print > "$work_dir/paths"
sort "$work_dir/paths" > "$work_dir/payload"
touch -d "@$builddate" .PKGINFO
printf '%s\n' .PKGINFO > "$work_dir/mtree-paths"
cat "$work_dir/payload" >> "$work_dir/mtree-paths"
set -- --uid 0 --gid 0 --uname root --gname root
bsdtar -cnf "$work_dir/mtree" --format=mtree \
    --options='!all,use-set,type,uid,gid,mode,time,size,sha256,link' \
    "$@" -T "$work_dir/mtree-paths"
gzip -n -c "$work_dir/mtree" > .MTREE
touch -d "@$builddate" .MTREE
printf '%s\n' .PKGINFO .MTREE > "$work_dir/package-paths"
cat "$work_dir/payload" >> "$work_dir/package-paths"
candidate="$work_dir/package.pkg.tar.zst"
bsdtar --no-fflags -cnf "$work_dir/package.tar" "$@" -T "$work_dir/package-paths"
zstd -q -19 -c "$work_dir/package.tar" > "$candidate"
zstd -q -t "$candidate"
bsdtar -tf "$candidate" >/dev/null
mv -f "$candidate" "$output"
echo "Created $output"
