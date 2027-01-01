#!/usr/bin/env bash
# Compiler wrapper for Blood: injects the system GTK/libadwaita/WebKitGTK
# development flags from pkg-config. Used as BLOOD_CC in the Nix dev shell and
# derivation; Blood's own Ffi.Link manifest is not expressive enough for pkg-config.
set -euo pipefail

pcs=(gtk4 libadwaita-1 webkitgtk-6.0 pangocairo gdk-pixbuf-2.0)
is_compile=0

for arg in "$@"; do
  case "$arg" in
    --version|-v|--help|-dumpmachine|-dumpversion|--print-*|-\#\#\#*)
      exec clang "$@"
      ;;
    -c)
      is_compile=1
      ;;
  esac
done

read -r -a cf <<< "$(pkg-config --cflags "${pcs[@]}")"
if [ "$is_compile" = 1 ]; then
  exec clang "${cf[@]}" "$@"
fi

read -r -a lf <<< "$(pkg-config --libs "${pcs[@]}")"
args=("$@")
out=()
inserted=0
for arg in "${args[@]}"; do
  # Blood passes a literal `--` before input files; linker inputs must come
  # before it, otherwise clang treats -l flags as source files.
  if [ "$arg" = "--" ] && [ "$inserted" = 0 ]; then
    out+=("${lf[@]}")
    inserted=1
  fi
  out+=("$arg")
done
if [ "$inserted" = 0 ]; then
  out+=("${lf[@]}")
fi
exec clang "${cf[@]}" "${out[@]}"
