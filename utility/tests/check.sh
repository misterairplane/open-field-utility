#!/bin/sh
# Builds and runs the check of utility_dsp.h on this computer.
cd "$(dirname "$0")" && c++ -std=c++17 -O2 -Wall -o /tmp/utility_check check.cpp && /tmp/utility_check
