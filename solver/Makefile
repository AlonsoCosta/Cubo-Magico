CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Iinclude -MMD -MP

BUILD_DIR := build

SOLVER_MAIN := src/main.cpp
PDB_MAIN := src/gerar_pdb.cpp
TEST_MAIN := tests/testes.cpp
BENCH_MAIN := tests/benchmark.cpp
HEUR_MAIN := tests/comparar_heuristicas.cpp

CORE_SRCS := $(filter-out $(SOLVER_MAIN) $(PDB_MAIN), $(wildcard src/*.cpp))
CORE_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(CORE_SRCS))

SOLVER_OBJ := $(BUILD_DIR)/$(SOLVER_MAIN:.cpp=.o)
PDB_OBJ := $(BUILD_DIR)/$(PDB_MAIN:.cpp=.o)
TEST_OBJ := $(BUILD_DIR)/$(TEST_MAIN:.cpp=.o)
BENCH_OBJ := $(BUILD_DIR)/$(BENCH_MAIN:.cpp=.o)
HEUR_OBJ := $(BUILD_DIR)/$(HEUR_MAIN:.cpp=.o)

DEPS := $(CORE_OBJS:.o=.d) $(SOLVER_OBJ:.o=.d) $(PDB_OBJ:.o=.d) $(TEST_OBJ:.o=.d) $(BENCH_OBJ:.o=.d) $(HEUR_OBJ:.o=.d)

.PHONY: all pdb pdb-arestas test test-completo bench heuristicas clean

all: solver

solver: $(CORE_OBJS) $(SOLVER_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

gerar_pdb: $(CORE_OBJS) $(PDB_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

testes: $(CORE_OBJS) $(TEST_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

benchmark: $(CORE_OBJS) $(BENCH_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

comparar_heuristicas: $(CORE_OBJS) $(HEUR_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

pdb: gerar_pdb
	./gerar_pdb ../data/quinas.bin

# Tabelas de 6 arestas (#10), ~41 MB cada. Opcionais: sem elas o solver usa só as quinas.
pdb-arestas: gerar_pdb
	./gerar_pdb --arestas 0 ../data/arestas_0.bin
	./gerar_pdb --arestas 1 ../data/arestas_1.bin

test: testes
	./testes

test-completo: testes
	./testes --completo

# Medições da #5 (poda, cópia x desfazer, nós/s). Leva alguns minutos.
bench: benchmark
	./benchmark

# Comparação das heurísticas da #10 (precisa de make pdb e make pdb-arestas).
heuristicas: comparar_heuristicas
	./comparar_heuristicas

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR) solver gerar_pdb testes benchmark comparar_heuristicas

-include $(DEPS)
