# Makefile for gathanG and gathan_viewer
# Rephael Wenger

##### MACROS #####

#GL_DIR = /usr/local/Mesa-6.4.2
GL_DIR = /usr
#MOTIF_DIR = /usr/X11R6
MOTIF_DIR = /usr

INCLUDES = -I$(MOTIF_DIR) -I$(GL_DIR)/include \
	-I$(GL_DIR)/widgets-mesa/include

LIBRARIES = -L$(MOTIF_DIR)/lib64 -L$(GL_DIR)/lib -L/usr/local/lib -L/usr/lib/x86_64-linux-gnu

# compiler option
#CC = /usr/local/gcc-4.1.1/bin/g++
CC = g++ 
#CFLAGS = -g -DDEBUG
CFLAGS =

OBJ_FILES = dummy.o triangle.o \
            old_gathan.o gathanG.o \
            crust2d.o conservative_crust2d.o nearest_recon2d.o \
            compute_pole_dir2d.o
EXECUTABLES = gathan_viewer
TAR_FILE = gathan.tar
DATA_FILES = data/tulip1.gw data/tulip2.gw data/tulip3.gw data/MPI_graph.gw data/mushroom.gtn data/star5.gtn data/star5_sharp.gtn

.C.o:
	$(CC) -c $(CFLAGS) $(INCLUDES) $<


all: $(EXECUTABLES)

triangle.o : triangle.c triangle.h
	gcc -c -O -DTRILIBRARY -DREDUCED -DCDT_ONLY triangle.c

$(EXECUTABLES): $(OBJ_FILES) #$$@.o
	$(CC) -o $@ $(CFLAGS) $(OBJ_FILES) $(INCLUDES) $(LIBRARIES) \
	-lm



tar:
	tar cvf $(TAR_FILE) *.C *.c *.h Makefile README $(DATA_FILES)

clean:
	rm -f $(EXECUTABLES) *.o core

