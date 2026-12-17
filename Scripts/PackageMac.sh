#!/bin/bash
set -euo pipefail

if [[ $# -ne 1 || ! $1 =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "Usage: $0 MAJOR.MINOR.PATCH" >&2
    exit 2
fi

project_dir="$(cd "$(dirname "$0")/.." && pwd)"
engine_dir="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
builds_root="${SPACESHIP_BUILDS_ROOT:-$(dirname "$project_dir")/Builds}"
destination="$builds_root/SpaceshipGame-v$1-macOS/Mac"
app_name=SpaceshipGame.app
destination_app="$destination/$app_name"

if [[ -e "$destination_app" ]]; then
    echo "Build already exists: $destination_app. Move it aside or choose a new version." >&2
    exit 1
fi

"$engine_dir/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun \
    "-project=$project_dir/SpaceshipGame.uproject" -noP4 -platform=Mac \
    -clientconfig=Development -build -cook -stage -pak -utf8output \
    "-ini:Game:[/Script/EngineSettings.GeneralProjectSettings]:ProjectVersion=$1"

staged_app="$project_dir/Saved/StagedBuilds/Mac/$app_name"
test -f "$staged_app/Contents/UE/SpaceshipGame/Content/Paks/SpaceshipGame-Mac.pak"

mkdir -p "$destination"
copy_dir="$(mktemp -d "$destination/.package.XXXXXXXX")"
trap 'rm -rf "$copy_dir"' EXIT
ditto "$staged_app" "$copy_dir/$app_name"
codesign --verify --deep --strict "$copy_dir/$app_name"
mv -n "$copy_dir/$app_name" "$destination_app"
if [[ -e "$copy_dir/$app_name" ]]; then
    echo "Build appeared at the destination during packaging: $destination_app" >&2
    exit 1
fi
echo "Packaged game: $destination_app"
