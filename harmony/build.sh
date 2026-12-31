#!/bin/sh
# build.sh: Droidmony's app for HarmonyOS, into build/assets/harmony.hap; without a signature, that is put on by the phone. Needs DevEco Studio (DEVECO: its folder Contents). Without it Droidmony is built without this app
cd "$(dirname "$0")"; C=${DEVECO:-/Applications/DevEco-Studio.app/Contents}; [ -d "$C/tools/hvigor" ] || { echo "DevEco Studio is not there: no app for HarmonyOS" >&2; exit 0; }
export DEVECO_SDK_HOME="$C/sdk" JAVA_HOME="$C/jbr/Contents/Home" NODE_HOME="$C/tools/node" PATH="$C/tools/node/bin:$C/tools/hvigor/bin:$C/jbr/Contents/Home/bin:$PATH"; W=../build/harmony; mkdir -p $W ../build/assets
# hvigor puts its results beside the sources: work on a copy
rsync -a --delete --exclude build --exclude .hvigor --exclude oh_modules ./ $W/; cd $W; rm -f entry/build/default/outputs/default/*.hap
hvigorw assembleHap --mode module -p product=default -p buildMode=release --no-daemon --analyze=false > build.log 2>&1; F=entry/build/default/outputs/default/entry-default-unsigned.hap; [ -f $F ] || { grep -E "ERROR|error|Error Message" build.log | head -40 >&2; exit 1; }; cp $F ../assets/harmony.hap
