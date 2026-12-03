CXX        ?= clang++
CXXFLAGS   ?= -std=c++17 -O2 -Wall -Wextra
CORPUS_FILE ?= ../lab1/corpus/extracted/stackexchange/docs.jsonl
INDEX_FILE  ?= build/index.bin

SRC := $(wildcard src/*.cpp)
OBJ := $(SRC:src/%.cpp=build/%.o)
DEP := $(OBJ:.o=.d)

BIN := build/bool_search

all: $(BIN)

$(BIN): $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/%.o: src/%.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude -MMD -MP -c $< -o $@

demo: $(BIN)
	./$(BIN) demo

# Индексация корпуса. Корпус по умолчанию --- вопросы ru.stackoverflow.com
# из первой работы (docs.jsonl), можно переопределить:
# make index CORPUS_FILE=../lab1/corpus/extracted/wiki/docs.jsonl
index: $(BIN)
	./$(BIN) build $(CORPUS_FILE) $(INDEX_FILE)

search: $(BIN)
	@test -n '$(QUERY)' || { echo 'Usage: make search QUERY="your query here"'; exit 2; }
	@test -f $(INDEX_FILE) || { echo "Index $(INDEX_FILE) not found. Run: make index [CORPUS_FILE=<path>]"; exit 1; }
	./$(BIN) search $(INDEX_FILE) '$(QUERY)'

stats: $(BIN)
	./$(BIN) stats

# Веб-интерфейс поверх CLI (http://127.0.0.1:8080)
UI_PORT ?= 8080
ui:
	@test -f $(INDEX_FILE) || { echo "Index $(INDEX_FILE) not found. Run: make index"; exit 1; }
	python3 ui/server.py $(CORPUS_FILE) $(INDEX_FILE) $(UI_PORT)

clean:
	rm -rf build

-include $(DEP)

.PHONY: all demo index search stats clean demo_search ui

demo_search:
	./$(BIN) search $(INDEX_FILE) "postgres"