#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

REPO="https://github.com/maks2604199-collab/KarmanFiling.git"
BRANCH="monster-escape-cpp"

if ! git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  git init
fi

git config user.name "maks2604199-collab" || true
git config user.email "maks2604199-collab@users.noreply.github.com" || true
git add -A
if ! git diff --cached --quiet; then
  git commit -m "Monster Escape C++ 3D multiplayer"
fi
git branch -M "$BRANCH"
if git remote get-url origin >/dev/null 2>&1; then
  git remote set-url origin "$REPO"
else
  git remote add origin "$REPO"
fi

echo "Pushing project to $BRANCH..."
git push -u origin "HEAD:$BRANCH"
echo "Done. Open GitHub Actions in the KarmanFiling repository."
