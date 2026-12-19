# Author: lw
# Project: Parking Lot Management System

CXX ?= g++
CXXFLAGS ?= -std=c++98 -Wall -Wextra -pedantic -O2
BUILD_DIR ?= ..\work\build
CORE_TEST_EXE := $(BUILD_DIR)\parking_core_tests.exe
FEE_TEST_EXE := $(BUILD_DIR)\fee_policy_tests.exe
PLATE_TEST_EXE := $(BUILD_DIR)\plate_validator_tests.exe
MEMBERSHIP_TEST_EXE := $(BUILD_DIR)\membership_tests.exe
CLOCK_TEST_EXE := $(BUILD_DIR)\clock_tests.exe
STORAGE_TEST_EXE := $(BUILD_DIR)\storage_tests.exe
APP_EXE := $(BUILD_DIR)\parking_lot.exe
GUI_EXE := $(BUILD_DIR)\parking_lot_gui.exe

.PHONY: all test clean

all: $(APP_EXE) $(GUI_EXE)

test: $(CORE_TEST_EXE) $(FEE_TEST_EXE) $(PLATE_TEST_EXE) $(MEMBERSHIP_TEST_EXE) $(CLOCK_TEST_EXE) $(STORAGE_TEST_EXE)
	if not exist "$(BUILD_DIR)\storage_test" mkdir "$(BUILD_DIR)\storage_test"
	$(CORE_TEST_EXE)
	$(FEE_TEST_EXE)
	$(PLATE_TEST_EXE)
	$(MEMBERSHIP_TEST_EXE)
	$(CLOCK_TEST_EXE)
	$(STORAGE_TEST_EXE) "$(BUILD_DIR)\storage_test"

$(CORE_TEST_EXE): src/parking_core.cpp src/fee_policy.cpp src/plate_validator.cpp src/membership.cpp tests/test_parking_core.cpp src/parking_core.h src/fee_policy.h src/plate_validator.h src/membership.h src/basic_types.h
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -Isrc src/parking_core.cpp src/fee_policy.cpp src/plate_validator.cpp src/membership.cpp tests/test_parking_core.cpp -o $(CORE_TEST_EXE)

$(FEE_TEST_EXE): src/fee_policy.cpp tests/test_fee_policy.cpp src/fee_policy.h src/basic_types.h
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -Isrc src/fee_policy.cpp tests/test_fee_policy.cpp -o $(FEE_TEST_EXE)

$(PLATE_TEST_EXE): src/plate_validator.cpp tests/test_plate_validator.cpp src/plate_validator.h
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -Isrc src/plate_validator.cpp tests/test_plate_validator.cpp -o $(PLATE_TEST_EXE)

$(MEMBERSHIP_TEST_EXE): src/membership.cpp src/plate_validator.cpp src/fee_policy.cpp tests/test_membership.cpp src/membership.h src/plate_validator.h src/fee_policy.h src/basic_types.h
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -Isrc src/membership.cpp src/plate_validator.cpp src/fee_policy.cpp tests/test_membership.cpp -o $(MEMBERSHIP_TEST_EXE)

$(CLOCK_TEST_EXE): src/clock.cpp src/membership.cpp src/plate_validator.cpp src/fee_policy.cpp tests/test_clock.cpp src/clock.h src/membership.h src/basic_types.h
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -Isrc src/clock.cpp src/membership.cpp src/plate_validator.cpp src/fee_policy.cpp tests/test_clock.cpp -o $(CLOCK_TEST_EXE)

$(STORAGE_TEST_EXE): src/storage.cpp src/service.cpp src/clock.cpp src/parking_core.cpp src/fee_policy.cpp src/plate_validator.cpp src/membership.cpp tests/test_storage.cpp src/storage.h src/service.h src/clock.h src/parking_core.h src/membership.h
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -Isrc src/storage.cpp src/service.cpp src/clock.cpp src/parking_core.cpp src/fee_policy.cpp src/plate_validator.cpp src/membership.cpp tests/test_storage.cpp -o $(STORAGE_TEST_EXE)

$(APP_EXE): src/main.cpp src/instance_lock.cpp src/parking_core.cpp src/fee_policy.cpp src/plate_validator.cpp src/membership.cpp src/clock.cpp src/storage.cpp src/visualizer.cpp
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -Isrc src/main.cpp src/instance_lock.cpp src/parking_core.cpp src/fee_policy.cpp src/plate_validator.cpp src/membership.cpp src/clock.cpp src/storage.cpp src/visualizer.cpp -o $(APP_EXE)

$(GUI_EXE): src/gui_main.cpp src/instance_lock.cpp src/service.cpp src/parking_core.cpp src/fee_policy.cpp src/plate_validator.cpp src/membership.cpp src/clock.cpp src/storage.cpp src/visualizer.cpp
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -mwindows -Isrc src/gui_main.cpp src/instance_lock.cpp src/service.cpp src/parking_core.cpp src/fee_policy.cpp src/plate_validator.cpp src/membership.cpp src/clock.cpp src/storage.cpp src/visualizer.cpp -o $(GUI_EXE) -lgdi32 -luser32

clean:
	if exist "$(BUILD_DIR)" rmdir /s /q "$(BUILD_DIR)"
