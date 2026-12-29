#!/bin/sh
# Baut Rules.bwextension und die Testklassen: build.sh <API-Jar oder Klassenordner> <Zielordner>
set -e
here=$(cd "$(dirname "$0")" && pwd); api=$1; out=$2
rm -rf "$out"; mkdir -p "$out/classes" "$out/test"
javac --release 17 -Xlint:all,-serial -cp "$api" -d "$out/classes" "$here"/src/rules/*.java
cp -R "$here/src/META-INF" "$out/classes/"
javac --release 17 -cp "$api:$out/classes" -d "$out/test" "$here/test/Sim.java"
(cd "$out/classes" && jar cf ../Rules.bwextension .)
echo "$api:$out/classes:$out/test" > "$out/classpath"
