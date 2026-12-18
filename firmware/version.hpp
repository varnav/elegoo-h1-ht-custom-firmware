#pragma once

// H1_VERSION follows upstream releases; the Makefile reads it to name the firmware and update files.
#define H1_VERSION "0.21"

// H1_BUILD names the source commit, e.g. 2612181318-7345cb2-dirty; the Makefile works it out
// and writes it to build/build_number.hpp. A build outside the Makefile shows "dev".
#if __has_include("build_number.hpp")
#include "build_number.hpp"
#endif
#ifndef H1_BUILD
#define H1_BUILD "dev"
#endif
