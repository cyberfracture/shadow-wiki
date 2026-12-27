#!/usr/bin/env bash

set -euo pipefail

if [ "$#" -ne 3 ]; then
    echo "usage: package-macos.sh <version> <build-directory> <output-directory>" >&2
    exit 2
fi

version=${1#v}
if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$ ]]; then
    echo "invalid release version: $version" >&2
    exit 2
fi
bundle_version=${version%%-*}
build_dir=$2
output_dir=$3

script_dir=$(cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(cd -- "$script_dir/.." && pwd)
mkdir -p -- "$output_dir"
output_dir=$(cd -- "$output_dir" && pwd)

work_dir=$(mktemp -d "${TMPDIR:-/tmp}/shadow-wiki-macos.XXXXXX")
trap 'rm -rf -- "$work_dir"' EXIT

icon_png="$repo_root/packaging/icons/shadow-wiki-512.png"
iconset="$work_dir/ShadowWiki.iconset"
icns="$work_dir/ShadowWiki.icns"
mkdir -p "$iconset"
sips -z 16 16 "$icon_png" --out "$iconset/icon_16x16.png" >/dev/null
sips -z 32 32 "$icon_png" --out "$iconset/icon_16x16@2x.png" >/dev/null
sips -z 32 32 "$icon_png" --out "$iconset/icon_32x32.png" >/dev/null
sips -z 64 64 "$icon_png" --out "$iconset/icon_32x32@2x.png" >/dev/null
sips -z 128 128 "$icon_png" --out "$iconset/icon_128x128.png" >/dev/null
sips -z 256 256 "$icon_png" --out "$iconset/icon_128x128@2x.png" >/dev/null
sips -z 256 256 "$icon_png" --out "$iconset/icon_256x256.png" >/dev/null
sips -z 512 512 "$icon_png" --out "$iconset/icon_256x256@2x.png" >/dev/null
cp "$icon_png" "$iconset/icon_512x512.png"
sips -z 1024 1024 "$icon_png" --out "$iconset/icon_512x512@2x.png" >/dev/null
iconutil -c icns "$iconset" -o "$icns"

cmake_args=(
    -S "$repo_root"
    -B "$build_dir"
    -G Ninja
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"
    -DCMAKE_OSX_DEPLOYMENT_TARGET="${SHADOWWIKI_MACOS_DEPLOYMENT_TARGET:-13.3}"
    -DSHADOWWIKI_VERSION="$version"
    -DSHADOWWIKI_BUNDLE_VERSION="$bundle_version"
    -DSHADOWWIKI_MACOS_ICON="$icns"
    -DSHADOWWIKI_TESTS=ON
)
if [ -n "${SHADOWWIKI_NUSKI_ROOT:-}" ]; then
    cmake_args+=("-DSHADOWWIKI_NUSKI_ROOT=$SHADOWWIKI_NUSKI_ROOT")
fi

cmake "${cmake_args[@]}"
cmake --build "$build_dir" --parallel
ctest --test-dir "$build_dir" --output-on-failure

built_app=$(find "$build_dir" -maxdepth 1 -name '*.app' -print -quit)
test -n "$built_app"

dmg_root="$work_dir/dmg"
app="$dmg_root/Shadow Wiki.app"
mkdir -p "$dmg_root"
cp -R "$built_app" "$app"
ln -s /Applications "$dmg_root/Applications"

executable=$(plutil -extract CFBundleExecutable raw -o - "$app/Contents/Info.plist")
binary="$app/Contents/MacOS/$executable"
archs=$(lipo -archs "$binary")
if [[ " $archs " != *" arm64 "* || " $archs " != *" x86_64 "* ]]; then
    echo "Expected arm64 and x86_64 in $binary, found: $archs" >&2
    exit 1
fi

resources="$app/Contents/Resources"
handbook="$resources/handbook"
mkdir -p "$handbook"
cp "$repo_root/LICENSE" "$repo_root/THIRD_PARTY.md" "$repo_root/README.md" "$resources/"
cp -R "$repo_root/LICENSES" "$resources/"

for file in LICENSE THIRD_PARTY.md README.md .shadow-wiki.json CONTRIBUTING.md CLA.md CORPORATE-CLA.md; do
    cp "$repo_root/$file" "$handbook/"
done
for dir in docs LICENSES examples cmake; do
    cp -R "$repo_root/$dir" "$handbook/"
done

for required in "$resources/ShadowWiki.icns" "$resources/LICENSE" "$resources/THIRD_PARTY.md" \
    "$resources/LICENSES/Unicode-3.0.txt" "$handbook/.shadow-wiki.json" "$handbook/README.md"; do
    test -s "$required"
done

codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"

"$binary" --version | grep -Fq "Shadow Wiki $version"
"$binary" "$handbook" --check
"$binary" "$handbook/examples/field-notes" --check
"$binary" --project "$handbook" --search "Shadow Wiki" >/dev/null

output="$output_dir/shadow-wiki-${version}-macos-universal.dmg"
rm -f "$output"
hdiutil create -volname "Shadow Wiki" -srcfolder "$dmg_root" -ov -format UDZO "$output"
hdiutil verify "$output"
echo "Created $output"
