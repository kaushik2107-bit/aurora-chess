# Plain-make build for OpenBench (and anything else that just wants a binary).
# CMake is still the development build and the only one that builds the tests.
#
# OpenBench runs:   make CC=<compiler> EXE=<output> [EVALFILE=<network>]
# Then it runs:     <output> bench
#
# The network named by EVALFILE is embedded in the binary, so it runs from any working directory.

EXE      ?= aurora
EVALFILE ?= data/nn-1c0000000000.nnue

# OpenBench passes the compiler as CC. This is a C++ engine, so CC becomes the C++ compiler unless CXX is also
# given on the command line.
ifeq ($(origin CC),command line)
    ifneq ($(origin CXX),command line)
        CXX := $(CC)
    endif
endif
ifeq ($(origin CXX),default)
    CXX := clang++
endif

SOURCES := $(wildcard src/*.cpp)
HEADERS := $(wildcard include/*.hpp)

# Same code-generation flags as the CMake Release build. PEXT (BMI2) and AVX2 are required.
AURORA_CXXFLAGS := -std=c++20 -O3 -flto -DNDEBUG -march=native -mtune=native -mbmi2 -mavx2 -Iinclude
AURORA_LDFLAGS  := -pthread -flto
# Link-time optimisation inlines across source files (about 10% faster). Clang needs its own linker for it.
ifneq ($(findstring clang,$(shell $(CXX) --version)),)
    AURORA_LDFLAGS += -fuse-ld=lld
endif
ifeq ($(OS),Windows_NT)
    # Static runtime, so the binary does not need the MinGW DLLs on PATH when OpenBench runs it.
    AURORA_LDFLAGS += -static
    # 8 MB stacks for every thread. Deep searches need more than 1 MB, which is lld's default on Windows
    # (GNU ld's is 2 MB); 1.1.3 crashed with a stack overflow because of this.
    AURORA_LDFLAGS += -Wl,--stack,8388608
endif

# Forward slashes only: the path ends up inside an assembler string, where backslashes are escapes.
EVALFILE_PATH := $(subst \,/,$(EVALFILE))
AURORA_DEFINES := -DAURORA_EVALFILE=\"$(EVALFILE_PATH)\"

.PHONY: all clean

all: $(EXE)

$(EXE): $(SOURCES) $(HEADERS) $(EVALFILE_PATH)
	$(CXX) $(AURORA_CXXFLAGS) $(AURORA_DEFINES) $(CXXFLAGS) $(SOURCES) -o $@ $(AURORA_LDFLAGS) $(LDFLAGS)

clean:
	-$(RM) $(EXE) $(EXE).exe
