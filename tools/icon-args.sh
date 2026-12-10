#!/bin/bash
# The options for the tool icon (one place: build.sh, release.sh and tools/wbdemo.sh use it). Tool types of Workbench:
# FULL starts the saver full screen (a double-click on a screensaver should not open a small window); an entry in
# brackets is switched off, shown as the example of what else can be set (SPEC section 3).
echo "--tooltype FULL --tooltype (SCENE=3) --tooltype (LOD=2) --tooltype (WATER=2) --tooltype (SCROLL)"
