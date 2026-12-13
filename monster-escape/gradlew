#!/usr/bin/env bash
set -euo pipefail
GRADLE_VERSION="8.7"
BASE="${GRADLE_USER_HOME:-$HOME/.gradle}/monster-escape"
DIST="$BASE/gradle-$GRADLE_VERSION"
if [[ ! -x "$DIST/bin/gradle" ]]; then
  mkdir -p "$BASE"
  ARCHIVE="$BASE/gradle-$GRADLE_VERSION-bin.zip"
  echo "Downloading Gradle $GRADLE_VERSION..."
  curl -fL "https://services.gradle.org/distributions/gradle-$GRADLE_VERSION-bin.zip" -o "$ARCHIVE"
  unzip -q -o "$ARCHIVE" -d "$BASE"
  rm -f "$ARCHIVE"
fi
exec "$DIST/bin/gradle" "$@"
