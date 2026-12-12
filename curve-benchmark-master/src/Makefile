CC=g++
CFLAGS=-c -Wall -O3 -I../stretchdenoise/src -I../fitconnect/src -I../hnn-crust-sgp16/src -I../connect2d-1.0.2 -I. `pkg-config --cflags mono-2`
LDFLAGS=-largtable2 -lgmp -lglut -lann -lGL -lGLU -lGLEW -lpng `pkg-config --libs mono-2` -I/usr/include/eigen3/
SOURCES=DisjointSets.cpp LenzWrapper.cpp Connect2DWrapper.cpp HnnCrustWrapper.cpp FitconnectWrapper.cpp StretchdenoiseWrapper.cpp OptimalTransportWrapper.cpp DISCURWrapper.cpp VICURWrapper.cpp Crawl.cpp CrawlWrapper.cpp Peel.cpp PeelWrapper.cpp CrustWrapper.cpp NNCrustWrapper.cpp CCrustWrapper.cpp Gathan1Wrapper.cpp GathanGWrapper.cpp CurveBenchmark.cpp
OBJECTS=$(SOURCES:.cpp=.o) ../connect2d-1.0.2/Connect2D.o ../fitconnect/src/Reconstruct2D.o ../hnn-crust-sgp16/src/Reconstruct2D.o ../stretchdenoise/src/ConstrainedLS.o ../stretchdenoise/src/PrecTimer.o ../stretchdenoise/src/Reconstruct2D.o ../stretchdenoise/src/circle.o ../crust-family/nearest_recon2d.o ../crust-family/crust2d.o ../crust-family/conservative_crust2d.o ../crust-family/old_gathan.o ../crust-family/gathanG.o ../crust-family/compute_pole_dir2d.o ../crust-family/triangle.o
EXECUTABLE=CurveBenchmark

all: $(SOURCES) $(EXECUTABLE)
	
$(EXECUTABLE): $(OBJECTS)
	$(CC) $(OBJECTS) -o $@ $(LDFLAGS)

.cpp.o:
	$(CC) $(CFLAGS) $< -o $@
 
 clean:
	rm -rf $(OBJECTS) $(EXECUTABLE)
