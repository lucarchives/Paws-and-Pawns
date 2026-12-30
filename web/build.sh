#!/bin/sh
# Produit la version web dans dist/web, à servir telle quelle. Seul Docker est nécessaire.
set -eu
cd "$(dirname "$0")/.."
docker run --rm -v "$PWD":/src emscripten/emsdk:7.0.5 make -C /src/web -j"${TACHES:-2}"
echo "Prêt : dist/web (pour l'essayer : python3 -m http.server -d dist/web 8000)"
