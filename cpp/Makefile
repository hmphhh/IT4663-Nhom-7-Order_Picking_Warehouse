CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Iinclude
BUILD_DIR := build
CORE_SRCS := src/core.cpp $(wildcard src/preprocess.cpp src/greedy.cpp src/local_search.cpp)

.PHONY: all alns-cli-mock test-alns-mock alns-cli test-alns clean

all: alns-cli-mock test-alns-mock

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/alns_cli_mock: src/alns.cpp src/alns_cli.cpp tests/mock_core.cpp include/core.hpp include/alns.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) src/alns.cpp src/alns_cli.cpp tests/mock_core.cpp -o $@

$(BUILD_DIR)/alns_test_mock: src/alns.cpp tests/alns_test.cpp tests/mock_core.cpp include/core.hpp include/alns.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) src/alns.cpp tests/alns_test.cpp tests/mock_core.cpp -o $@

alns-cli-mock: $(BUILD_DIR)/alns_cli_mock

test-alns-mock: $(BUILD_DIR)/alns_test_mock
	./$(BUILD_DIR)/alns_test_mock

$(BUILD_DIR)/alns_cli: src/alns.cpp src/alns_cli.cpp $(CORE_SRCS) include/core.hpp include/alns.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) src/alns.cpp src/alns_cli.cpp $(CORE_SRCS) -o $@

$(BUILD_DIR)/alns_test: src/alns.cpp tests/alns_test.cpp $(CORE_SRCS) include/core.hpp include/alns.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) src/alns.cpp tests/alns_test.cpp $(CORE_SRCS) -o $@

alns-cli: $(BUILD_DIR)/alns_cli

test-alns: $(BUILD_DIR)/alns_test
	./$(BUILD_DIR)/alns_test

clean:
	rm -rf $(BUILD_DIR)
