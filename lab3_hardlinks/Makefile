CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pedantic -O2

all: dedup

dedup: dedup.cpp
	$(CXX) $(CXXFLAGS) -o dedup dedup.cpp

clean:
	rm -f dedup

.PHONY: all clean
