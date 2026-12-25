#!/bin/sh
for i in 1 2 3; do /tmp/sim_test | grep -E "roundtrip|RESULT"; done
