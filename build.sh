#!/bin/sh
# Compile, teste, puis produit dist/pawsandpawns.nro et dist/PawsAndPawns-<version>.zip (à extraire sur la carte SD). Seul Docker est nécessaire.
set -eu
cd "$(dirname "$0")"
mkdir -p dist
docker build -q -t pawsandpawns-build - < Dockerfile > /dev/null
docker run --rm -v "$PWD":/src -w /src pawsandpawns-build sh -euc '
    # Compilations successives et 4 tâches : Docker Desktop a souvent peu de mémoire.
    cmake -S . -B /tmp/desk -G Ninja > /dev/null
    ninja -j4 -C /tmp/desk
    . /opt/devkitpro/switchvars.sh
    /opt/devkitpro/portlibs/switch/bin/aarch64-none-elf-cmake -S . -B /tmp/nx -G Ninja > /dev/null
    ninja -j4 -C /tmp/nx > /tmp/nx.log || { cat /tmp/nx.log; exit 1; }
    cd /tmp/desk && ctest -j4 --output-on-failure --repeat until-pass:2
    cp /tmp/nx/pawsandpawns.nro /src/dist/
    version=$(sed -n "s/^project(PawsAndPawns VERSION \([0-9.]*\).*/\1/p" /src/CMakeLists.txt)
    mkdir -p /tmp/sd/switch /tmp/sd/PawsAndPawns-info
    cp /tmp/nx/pawsandpawns.nro /tmp/sd/switch/
    cd /src && cp README.md README.fr.md README.es.md README.ru.md LICENSE COPYING THIRD_PARTY_NOTICES /tmp/sd/PawsAndPawns-info/
    cp INSTALL.txt /tmp/sd/
    cd /tmp/sd && rm -f /src/dist/PawsAndPawns-*.zip && cmake -E tar cf "/src/dist/PawsAndPawns-$version.zip" --format=zip INSTALL.txt switch PawsAndPawns-info'
echo "Prêt : dist/pawsandpawns.nro et le paquet .zip pour la carte SD"
