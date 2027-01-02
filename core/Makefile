# Project Axiom — Built from scratch. Engineered for the future.
# Copyright (c) 2026 Omid Teimory. All rights reserved.

# ==============================================================================
# MANDATORY LICENSE ACCEPTANCE GATE (CLICKWRAP / COMMAND-WRAP ASSENT)
# ==============================================================================
AXIOM_ACCEPT_LICENSE ?= OFF
ifneq ($(AXIOM_ACCEPT_LICENSE),ON)
$(error [!] MANDATORY LICENSE v2.0 ACCEPTANCE REQUIRED (NOT OPEN SOURCE). Durable local copy: ../LICENSE | Direct URL: https://github.com/omid2007hope/PROJECT-AXIOM-AI-LLM/blob/main/LICENSE | Re-run make with AXIOM_ACCEPT_LICENSE=ON to accept)
endif

CXX      ?= g++
CXXFLAGS  = -O2 -Wall -std=c++23 -MMD -MP -Iinclude

# ─── CUDA ─────────────────────────────────────────────────────────────────────
CUDA_DIR     ?= C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v13.3
MSVC_BIN     ?= C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64
CUDA_ARCH    ?= -gencode arch=compute_89,code=[sm_89,compute_89]
CUDA_LIB_DIR  = $(CUDA_DIR)/lib/x64
NVCC          = "$(CUDA_DIR)/bin/nvcc.exe"
# sm_89 = RTX 4080 Laptop (Ada Lovelace, compute capability 8.9) with PTX fallback
# -ccbin points to MSVC compiler (cl.exe) which is strictly required by nvcc on Windows
# Note: NVCC on Windows with MSVC host currently supports up to --std=c++20 (--std=c++23 pending CUDA MSVC qualification)
NVCCFLAGS = -O3 $(CUDA_ARCH) --std=c++20 -ccbin "$(MSVC_BIN)" \
            -I"$(CUDA_DIR)/include" -Ithird_party/cutlass/include -Iinclude --expt-relaxed-constexpr \
            -Xcompiler "/O2,/Zc:preprocessor,/Zc:__cplusplus,/permissive"

CUDA_SRC_DIR = src/CUDA
CUDA_SRCS    = $(wildcard $(CUDA_SRC_DIR)/gpu/*.cu) \
               $(wildcard $(CUDA_SRC_DIR)/kernel/*.cu) \
               $(wildcard $(CUDA_SRC_DIR)/util/*.cu)

# ─── CPU sources ─────────────────────────────────────────────────────────────
SRC_DIR  = src
TEST_DIR = test
UTIL_DIR = util

UTIL_SRCS       = $(wildcard $(UTIL_DIR)/*.cpp) $(wildcard $(UTIL_DIR)/decompressor/*.cpp) $(wildcard $(UTIL_DIR)/compressor/*.cpp)
CORE_SRCS       = $(filter-out $(SRC_DIR)/main.cpp $(SRC_DIR)/axiom_c_api.cpp, $(wildcard $(SRC_DIR)/*.cpp)) $(UTIL_SRCS)
TEST_SUITE_SRCS = $(wildcard $(TEST_DIR)/*.cpp)

# ─── Object files for incremental compilation ─────────────────────────────────
CORE_OBJS       = $(CORE_SRCS:.cpp=.o)
TEST_SUITE_OBJS = $(TEST_SUITE_SRCS:.cpp=.o)
APP_MAIN_OBJ    = $(SRC_DIR)/main.o
TEST_MAIN_OBJ   = build/main_test.o
APP_OBJS        = $(APP_MAIN_OBJ) $(CORE_OBJS)
TEST_OBJS       = $(TEST_MAIN_OBJ) $(CORE_OBJS) $(TEST_SUITE_OBJS)

# ─── Output targets ───────────────────────────────────────────────────────────
APP_TARGET       = app.exe
TEST_TARGET      = test.exe
TEST_LOSS_TARGET = test_loss.exe
TEST_LOSS_SRC    = test/CUDA/test_loss.cu
TEST_FORWARD_BACKWARD_ISOLATION_SRC = test/CUDA/isolation/test_forward_backward.cu
TEST_FORWARD_BACKWARD_ISOLATION_TARGET = test_forward_backward.exe
DLL_TARGET       = build/axiom_core.dll
DLL_SRCS         = src/axiom_c_api.cpp src/ai.cpp src/transfer.cpp src/cuda_graph.cpp src/interface.cpp src/paged_cache.cpp src/training.cpp $(UTIL_SRCS)
DLL_OBJS         = $(DLL_SRCS:.cpp=.o)

# ─── Default: compile everything ──────────────────────────────────────────────
.PHONY: all clean dll test test_loss test_forward_backward

all: $(APP_TARGET) $(TEST_TARGET) $(TEST_LOSS_TARGET) $(TEST_FORWARD_BACKWARD_ISOLATION_TARGET) dll

CUDA_OBJS    = $(CUDA_SRCS:.cu=.cu.obj)
CUDA_HEADERS = $(wildcard include/*.h $(CUDA_SRC_DIR)/*.cuh $(CUDA_SRC_DIR)/*/*.cuh)
CPU_DEPS     = $(APP_OBJS:.o=.d) $(TEST_SUITE_OBJS:.o=.d) $(TEST_MAIN_OBJ:.o=.d) src/axiom_c_api.d

# ─── Object compilation pattern rule ──────────────────────────────────────────
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TEST_MAIN_OBJ): $(SRC_DIR)/main.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -DAXIOM_TEST_RUNNER -c $< -o $@

%.cu.obj: %.cu $(CUDA_HEADERS)
	$(NVCC) $(NVCCFLAGS) -DBUILDING_CUDA_DLL -c $< -o $@

# ─── Compile CUDA sources into a single DLL ───────────────────────────────────
# Build a shared library so MSVC's linker handles all MSVC-specific symbols.
CUDA_DLL  = cuda_transfer.dll
CUDA_LINK = $(CUDA_DLL)
$(CUDA_DLL): $(CUDA_OBJS)
	$(NVCC) $(NVCCFLAGS) -shared $(CUDA_OBJS) -o $(CUDA_DLL)

# ─── Link CPU + GPU into the app ──────────────────────────────────────────────
$(APP_TARGET): $(APP_OBJS) $(CUDA_DLL)
	$(CXX) $(CXXFLAGS) $(APP_OBJS) $(CUDA_LINK) -o $(APP_TARGET) -ldxgi -lpsapi -lws2_32 -lz -licuuc -licuin -licudt

# ─── Link CPU + GPU into the test binary ──────────────────────────────────────
$(TEST_TARGET): $(TEST_OBJS) $(CUDA_DLL)
	$(CXX) $(CXXFLAGS) $(TEST_OBJS) $(CUDA_LINK) -o $(TEST_TARGET) -ldxgi -lpsapi -lws2_32 -lz -licuuc -licuin -licudt

# ─── Shared library DLL target for Python bindings ───────────────────────────
dll: $(DLL_OBJS) $(CUDA_DLL)
	@mkdir -p build ../build
	$(CXX) $(CXXFLAGS) -shared -o $(DLL_TARGET) $(DLL_OBJS) $(CUDA_LINK) -ldxgi -lpsapi -lws2_32 -lz -licuuc -licuin -licudt
	@cp -f $(DLL_TARGET) ../build/axiom_core.dll

# ─── CUDA Kernel Loss Test Binary ─────────────────────────────────────────────
test_loss: $(TEST_LOSS_TARGET)

$(TEST_LOSS_TARGET): $(TEST_LOSS_SRC) $(CUDA_DLL)
	$(NVCC) $(NVCCFLAGS) -I$(SRC_DIR) $< cuda_transfer.lib -o $@

# --- CUDA Kernel Forward and Backward pass test in isolation ------------------
test_forward_backward: $(TEST_FORWARD_BACKWARD_ISOLATION_TARGET)

$(TEST_FORWARD_BACKWARD_ISOLATION_TARGET): $(TEST_FORWARD_BACKWARD_ISOLATION_SRC) $(CUDA_DLL)
	$(NVCC) $(NVCCFLAGS) -I$(SRC_DIR) $< cuda_transfer.lib -o $@

# ─── Clean ────────────────────────────────────────────────────────────────────
clean:
	-rm -f $(APP_TARGET) $(TEST_TARGET) $(TEST_LOSS_TARGET) $(TEST_FORWARD_BACKWARD_ISOLATION_TARGET) $(CUDA_DLL) cuda_transfer.lib cuda_transfer.exp $(DLL_TARGET) ../build/axiom_core.dll *.o *.obj *.exp *.lib *.d *.tmp test_*.exe test_*.axiom corrupt_*.axiom weights.axiom vocab.axiom training/*.axiom training/*.tmp models/*.tmp database/*.bin database/*.axiom database/*.tmp database/models/*.axiom database/models/*.bin database/models/*.tmp ../database/*.bin ../database/*.axiom ../database/*.tmp ../database/models/*.axiom ../database/models/*.bin ../database/models/*.tmp build/*.o build/*.d build/*.dll $(APP_OBJS) $(TEST_SUITE_OBJS) $(CUDA_OBJS) $(CPU_DEPS) src/CUDA/*/*.cu.obj src/CUDA/*/*.cu.d

# ─── Run tests ────────────────────────────────────────────────────────────────
test: $(TEST_TARGET) $(TEST_LOSS_TARGET) $(TEST_FORWARD_BACKWARD_ISOLATION_TARGET)
	./$(TEST_TARGET) --test
	./$(TEST_LOSS_TARGET)
	./$(TEST_FORWARD_BACKWARD_ISOLATION_TARGET)

-include $(CPU_DEPS)
