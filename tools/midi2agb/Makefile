GIT_VERSION := $(shell git describe --abbrev=7 --dirty --always --tags 2>/dev/null || echo unknown)

CXX ?= g++
CXXFLAGS = -Wall -Wextra -Wconversion -std=c++17 -O2 -g -DGIT_VERSION=\"$(GIT_VERSION)\"
EXE :=
ifeq ($(OS),Windows_NT)
  EXE := .exe
endif
BINARY = midi2agb$(EXE)

# Needs to recompile for B_NUM_LOW_HEALTH_BEEPS in battle.h
EXPANSION_BATTLE_CONFIG := ../../include/config/battle.h

SRC_FILES = midi2agb.cpp
OBJ_FILES = $(SRC_FILES:.cpp=.o) cppmidi/cppmidi.o

.PHONY: all clean
all: $(BINARY)
	@:

clean:
	$(RM) $(OBJ_FILES) midi2agb midi2agb.exe

midi2agb.o: midi2agb.cpp cppmidi/cppmidi.h $(EXPANSION_BATTLE_CONFIG)
	$(CXX) $(CXXFLAGS) -c $< -o $@

cppmidi/cppmidi.o: cppmidi/cppmidi.cpp cppmidi/cppmidi.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BINARY): $(OBJ_FILES)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^
