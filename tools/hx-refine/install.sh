#!/usr/bin/env bash
# Installs hx-refine from this checkout into $XDG_DATA_HOME/hx-refine/venv with the locked versions (uv.lock);
# the player finds it there. Models are separate: hx-refine install <model>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
venv=${XDG_DATA_HOME:-$HOME/.local/share}/hx-refine/venv
command -v uv >/dev/null || { echo "uv is needed: https://docs.astral.sh/uv/" >&2; exit 1; }
UV_PROJECT_ENVIRONMENT=$venv uv sync --project "$here" --frozen --no-dev --no-editable --reinstall-package hx-refine
echo "hx-refine: $venv/bin/hx-refine"
