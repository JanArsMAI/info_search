CXX      = clang++
CXXFLAGS = -std=c++17 -O2 -Wall
TARGET   = text_analyzer
UNIT_TESTS = tests/unit_tests
CORPORA  = ../lab1/corpus/extracted/stackexchange/docs.jsonl ../lab1/corpus/extracted/wiki/docs.jsonl

all: $(TARGET)

$(TARGET): text_analyzer.cpp
	$(CXX) $(CXXFLAGS) -o $@ $<

$(UNIT_TESTS): tests/unit_tests.cpp text_analyzer.cpp
	$(CXX) $(CXXFLAGS) -o $@ tests/unit_tests.cpp

run: $(TARGET)
	./$(TARGET) $(CORPORA)

test: $(TARGET)
	./$(TARGET) --test

unit-test: $(UNIT_TESTS)
	./$(UNIT_TESTS)

stem-demo: $(TARGET)
	./$(TARGET) --stem-demo

stem: $(TARGET)
	./$(TARGET) $(CORPORA) --stem

freq: $(TARGET)
	./$(TARGET) $(CORPORA) --freq term_freq.csv

zipf: freq
	python3 draw_zipf.py
	cp zipf.pdf report/

clean:
	rm -f $(TARGET) $(UNIT_TESTS) term_freq.csv

.PHONY: all run test unit-test clean
