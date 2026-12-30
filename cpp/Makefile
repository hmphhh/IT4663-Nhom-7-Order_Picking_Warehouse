CXX       := g++
CXXFLAGS  := -std=c++17 -O2 -Wall -Wextra -Iinclude
BUILD_DIR := build

ifeq ($(OS),Windows_NT)
    EXE := .exe
else
    EXE :=
endif

CORE_SRCS     := src/core.cpp $(wildcard src/preprocess.cpp src/greedy.cpp src/local_search.cpp)
MAIN_SRC      := src/main.cpp
TEST_SRC      := tests/test_suite.cpp
ALNS_SRC      := src/alns.cpp
ALNS_CLI_SRC  := src/alns_cli.cpp
ALNS_TEST_SRC := tests/alns_test.cpp
MOCK_CORE_SRC := tests/mock_core.cpp

REAL_TARGETS := $(BUILD_DIR)/warehouse_cli$(EXE) $(BUILD_DIR)/test_suite$(EXE)
ifneq ($(wildcard $(ALNS_SRC)),)
    ifneq ($(wildcard $(ALNS_CLI_SRC)),)
        REAL_TARGETS += $(BUILD_DIR)/alns_cli$(EXE)
    endif
    ifneq ($(wildcard $(ALNS_TEST_SRC)),)
        REAL_TARGETS += $(BUILD_DIR)/alns_test$(EXE)
    endif
endif

.PHONY: all warehouse-cli test-core alns-cli test-alns alns-cli-mock test-alns-mock test clean

all: $(REAL_TARGETS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/warehouse_cli$(EXE): $(CORE_SRCS) $(MAIN_SRC) include/core.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) $(MAIN_SRC) -o $@

$(BUILD_DIR)/test_suite$(EXE): $(CORE_SRCS) $(TEST_SRC) include/core.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) $(TEST_SRC) -o $@

$(BUILD_DIR)/alns_cli$(EXE): $(ALNS_SRC) $(ALNS_CLI_SRC) $(CORE_SRCS) include/core.hpp include/alns.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(ALNS_SRC) $(ALNS_CLI_SRC) $(CORE_SRCS) -o $@

$(BUILD_DIR)/alns_test$(EXE): $(ALNS_SRC) $(ALNS_TEST_SRC) $(CORE_SRCS) include/core.hpp include/alns.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(ALNS_SRC) $(ALNS_TEST_SRC) $(CORE_SRCS) -o $@

$(BUILD_DIR)/alns_cli_mock$(EXE): $(ALNS_SRC) $(ALNS_CLI_SRC) $(MOCK_CORE_SRC) include/core.hpp include/alns.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(ALNS_SRC) $(ALNS_CLI_SRC) $(MOCK_CORE_SRC) -o $@

$(BUILD_DIR)/alns_test_mock$(EXE): $(ALNS_SRC) $(ALNS_TEST_SRC) $(MOCK_CORE_SRC) include/core.hpp include/alns.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(ALNS_SRC) $(ALNS_TEST_SRC) $(MOCK_CORE_SRC) -o $@

warehouse-cli: $(BUILD_DIR)/warehouse_cli$(EXE)

test-core: $(BUILD_DIR)/test_suite$(EXE)
	./$(BUILD_DIR)/test_suite$(EXE)

alns-cli: $(BUILD_DIR)/alns_cli$(EXE)

test-alns: $(BUILD_DIR)/alns_test$(EXE)
	./$(BUILD_DIR)/alns_test$(EXE)

alns-cli-mock: $(BUILD_DIR)/alns_cli_mock$(EXE)

test-alns-mock: $(BUILD_DIR)/alns_test_mock$(EXE)
	./$(BUILD_DIR)/alns_test_mock$(EXE)

test: test-core
ifneq ($(wildcard $(ALNS_SRC)),)
ifneq ($(wildcard $(ALNS_TEST_SRC)),)
	$(MAKE) test-alns
endif
endif

clean:
	rm -rf $(BUILD_DIR)
