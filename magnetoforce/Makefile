# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
# KISS build. No cmake, no test framework.
CXX      ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Iinclude -Itests
BUILD    := build
SRC      := src/magnetoforce.cpp src/params.cpp src/lut.cpp
TESTS    := test_analytic test_soak test_clamp_regression test_lut

.PHONY: all test clean
all: $(addprefix $(BUILD)/,$(TESTS))

$(BUILD)/%: tests/%.cpp $(SRC) include/magnetoforce/magnetoforce.h
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ $< $(SRC)

test: all
	@fail=0; for t in $(TESTS); do ./$(BUILD)/$$t || fail=1; done; exit $$fail

clean:
	rm -rf $(BUILD)
