#!/bin/sh
set -e
cd /mnt/c/Users/iz2rp/.gemini/antigravity/scratch/micropolis-xbox360
SRCS="src/app.cpp src/mesh_builder.cpp src/textures.cpp src/ui.cpp src/localization.cpp src/audio.cpp engine/*.cpp"
g++ -O2 -std=c++17 -Wall -Wextra -Isrc -Iengine host_tests/render_preview.cpp $SRCS -Wno-deprecated-declarations -Wno-unused-parameter -Wno-sign-compare -Wno-unused-variable -Wno-unused-but-set-variable -Wno-missing-field-initializers -o /tmp/render_preview
/tmp/render_preview > /dev/null
python3 tools/ppm2png.py
g++ -O2 -std=c++17 -Isrc -Iengine host_tests/sim_test.cpp $SRCS -Wno-deprecated-declarations -o /tmp/sim_test
/tmp/sim_test | grep -E "PASS|FAIL|RESULT|heaviest"
