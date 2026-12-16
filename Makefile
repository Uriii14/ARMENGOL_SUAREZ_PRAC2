CC = gcc
LD = gcc
CFLAGS = -g -O3 -pg -Wall -pedantic -c
LDFLAGS = -O3 -pg -o

# libraries
LIBS = -L. -lm -pthread
INCLUDES = -I.

# Treat NT and non-NT windows the same
ifeq ($(OS),Windows_NT)
	OS = Windows
endif

ifeq ($(OS),Windows)
	EXE = .exe
	DEL = del
else	#assume Linux/Unix
	EXE =
	DEL = rm
endif

all:	AntTspConc$(EXE)

OBJ = AntTspConc.o Ant.o Tsp.o

AntTspConc$(EXE):	$(OBJ)
		$(LD) $(OBJ) $(LIBS) $(LDFLAGS) $@

%.o: 	%.c %.h
		$(CC) $(INCLUDES) $(CFLAGS) $<

clean:
		$(DEL) *.o
		$(DEL) AntTspConc$(EXE)
