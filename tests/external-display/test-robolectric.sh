#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; cd "$ROOT"
: "${ANDROID_JAR:?}" "${ROBO_LIBS:?directory of Robolectric 4.14.1 and its dependencies}" "${ANDROIDX_JARS:?monitor and espresso jars}" "${ROBO_FRAMEWORK:?android-all-instrumented API 34 + 35}"
OUT="${OUT:-$PWD/build/output-qa}"; mkdir -p "$OUT/classes" "$OUT/tmp"
: "${KOTLIN_HOME:?path to Kotlin compiler}"
python3 tests/external-display/qa/make_adapter.py "$OUT/MainRouteHarness.java"
"$KOTLIN_HOME/bin/kotlinc" shared/src/commonMain/kotlin/Panel.kt -jvm-target 1.8 -d "$OUT/panel.jar"
cp="$ANDROID_JAR:$OUT/panel.jar:$KOTLIN_HOME/lib/kotlin-stdlib.jar"; for f in "$ROBO_LIBS"/*.jar "$ANDROIDX_JARS"/*.jar;do cp="$cp:$f";done
java -m jdk.compiler/com.sun.tools.javac.Main -encoding UTF-8 -cp "$cp" -d "$OUT/classes" \
 app/src/main/java/moe/n4tsu/ash/{DesktopGeometry,GuestOutput,GuestTrackpad}.java tests/external-display/probe/OutputProbeActivity.java tests/external-display/qa/*.java "$OUT/MainRouteHarness.java"
java -Drobolectric.createActivityContexts=true -Djava.io.tmpdir="$OUT/tmp" -Drobolectric.offline=true -Drobolectric.dependency.dir="$ROBO_FRAMEWORK" -cp "$OUT/classes:$cp" \
 org.junit.runner.JUnitCore moe.n4tsu.ash.GuestTrackpadTest moe.n4tsu.ash.GuestOutputTest moe.n4tsu.ash.MainRouteTest
