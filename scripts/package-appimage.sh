#!/bin/sh

set -eu

from_build=false
if [ "${1:-}" = --from-build ]; then
    from_build=true
    shift
fi
if [ "$#" -ne 3 ]; then
    echo "usage: package-appimage.sh [--from-build] <version> <build-directory> <output-directory>" >&2
    exit 2
fi

version=${1#v}
printf '%s\n' "$version" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$' || {
    echo "invalid release version: $version" >&2
    exit 2
}
build_dir=$2
output_dir=$3
linuxdeploy=${LINUXDEPLOY:-linuxdeploy}

command -v cmake >/dev/null 2>&1 || { echo "cmake is required" >&2; exit 1; }
command -v "$linuxdeploy" >/dev/null 2>&1 || { echo "linuxdeploy is required" >&2; exit 1; }
mkdir -p -- "$output_dir"
output_dir=$(CDPATH= cd -- "$output_dir" && pwd)

case "$(uname -m)" in
    x86_64|amd64) release_arch=x86_64 ;;
    aarch64|arm64) release_arch=aarch64 ;;
    *) echo "unsupported Linux architecture: $(uname -m)" >&2; exit 1 ;;
esac

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH= cd -- "$script_dir/.." && pwd)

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

app_dir="$build_dir/AppDir"
cmake -E remove_directory "$app_dir"
DESTDIR="$app_dir" cmake --install "$build_dir" --prefix /usr

desktop="$app_dir/usr/share/applications/com.cyberfracture.shadowwiki.desktop"
metadata="$app_dir/usr/share/metainfo/com.cyberfracture.shadowwiki.appdata.xml"
icon="$app_dir/usr/share/icons/hicolor/512x512/apps/com.cyberfracture.shadowwiki.png"
licenses="$app_dir/usr/share/licenses/shadow-wiki"
handbook="$app_dir/usr/share/shadow-wiki"

desktop-file-validate "$desktop"
appstreamcli validate --no-net "$metadata"

output="$output_dir/shadow-wiki-${version}-${release_arch}.AppImage"
channel=latest
case "$version" in *-*) channel="v$version" ;; esac
update_information="gh-releases-zsync|cyberfracture|shadow-wiki|$channel|shadow-wiki-*-${release_arch}.AppImage.zsync"

NO_STRIP=1 LDAI_NO_APPSTREAM=1 LDAI_VERSION="$version" LDAI_OUTPUT="$output" \
    LDAI_UPDATE_INFORMATION="$update_information" "$linuxdeploy" \
    --appdir "$app_dir" \
    --executable "$app_dir/usr/bin/shadow-wiki" \
    --desktop-file "$desktop" \
    --icon-file "$icon" \
    --output appimage

# linuxdeploy's bundled zsyncmake writes the sidecar into the working directory.
zsync="$(basename "$output").zsync"
if [ -f "$zsync" ] && [ ! "$zsync" -ef "$output.zsync" ]; then
    mv "$zsync" "$output.zsync"
fi

test -x "$output"
test -s "$output.zsync"
test -x "$app_dir/usr/bin/shadow-wiki"
test -s "$handbook/.shadow-wiki.json"
for file in LICENSE THIRD_PARTY.md Unicode-3.0.txt md4c.txt nlohmann-json.txt LicenseRef-ShadowWiki-Commercial.txt; do
    test -s "$licenses/$file"
done

python3 "$script_dir/check-appimage-update.py" "$output" --expected-channel "$update_information"
APPIMAGE_EXTRACT_AND_RUN=1 "$output" --appimage-version >/dev/null
APPIMAGE_EXTRACT_AND_RUN=1 "$output" --version | grep -Fq "Shadow Wiki $version"
APPIMAGE_EXTRACT_AND_RUN=1 "$output" "$handbook" --check
echo "Created $output"
