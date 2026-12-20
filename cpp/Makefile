CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Iinclude

ifeq ($(OS),Windows_NT)
    EXE := .exe
else
    EXE :=
endif

CORE_SRCS := src/core.cpp src/preprocess.cpp src/greedy.cpp src/local_search.cpp
MAIN_SRC  := src/main.cpp
TEST_SRC  := tests/test_suite.cpp

ALNS_SRC      := src/alns.cpp
ALNS_CLI_SRC  := src/alns_cli.cpp
ALNS_TEST_SRC := tests/alns_test.cpp

TARGETS := warehouse_cli$(EXE) test_suite$(EXE)
ifneq ($(wildcard $(ALNS_SRC)),)
    ifneq ($(wildcard $(ALNS_CLI_SRC)),)
        TARGETS += alns_cli$(EXE)
    endif
    ifneq ($(wildcard $(ALNS_TEST_SRC)),)
        TARGETS += alns_test$(EXE)
    endif
endif

.PHONY: all test clean

all: $(TARGETS)

warehouse_cli$(EXE): $(CORE_SRCS) $(MAIN_SRC) include/core.hpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) $(MAIN_SRC) -o $@

test_suite$(EXE): $(CORE_SRCS) $(TEST_SRC) include/core.hpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) $(TEST_SRC) -o $@

alns_cli$(EXE): $(CORE_SRCS) $(ALNS_SRC) $(ALNS_CLI_SRC) include/core.hpp include/alns.hpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) $(ALNS_SRC) $(ALNS_CLI_SRC) -o $@

alns_test$(EXE): $(CORE_SRCS) $(ALNS_SRC) $(ALNS_TEST_SRC) include/core.hpp include/alns.hpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) $(ALNS_SRC) $(ALNS_TEST_SRC) -o $@

test: test_suite$(EXE)
	./test_suite$(EXE)
ifneq ($(wildcard $(ALNS_SRC)),)
ifneq ($(wildcard $(ALNS_TEST_SRC)),)
	$(MAKE) alns_test$(EXE)
	./alns_test$(EXE)
endif
endif

clean:
	rm -f warehouse_cli warehouse_cli.exe test_suite test_suite.exe alns_cli alns_cli.exe alns_test alns_test.exe
