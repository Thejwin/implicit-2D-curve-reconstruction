CC=g++
CFLAGS=-c -Wall -Idisjointsets
LDFLAGS=-lgmp
SOURCES=TestConnect2D.cpp Connect2D.cpp disjointsets/DisjointSets.cpp
OBJECTS=$(SOURCES:.cpp=.o)
EXECUTABLE=connect

all: $(SOURCES) $(EXECUTABLE)
	
$(EXECUTABLE): $(OBJECTS) 
	$(CC) $(OBJECTS) -o $@ $(LDFLAGS)

.cpp.o:
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -rf $(OBJECTS) connect examples/*.svg examples/*.bnd
