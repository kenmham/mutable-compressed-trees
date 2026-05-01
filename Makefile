CC      = cc
CFLAGS  = -O2 -Wall -Wextra
LDLIBS  = -lm

# Shared objects
COMMON  = chain.o builder.o

all: test_builder experiments tictactoe ttt_viz

# LIBRARIES
chain.o: chain.c chain.h
	$(CC) $(CFLAGS) -c chain.c

builder.o: builder.c builder.h chain.h
	$(CC) $(CFLAGS) -c builder.c

trees.o: trees.c trees.h chain.h
	$(CC) $(CFLAGS) -c trees.c

# BINARIES
test_builder: test_builder.c $(COMMON)
	$(CC) $(CFLAGS) -o $@ test_builder.c $(COMMON) $(LDLIBS)

experiments: experiments.c $(COMMON) trees.o
	$(CC) $(CFLAGS) -o $@ experiments.c $(COMMON) trees.o $(LDLIBS)

tictactoe: tictactoe.c $(COMMON)
	$(CC) $(CFLAGS) -o $@ tictactoe.c $(COMMON) $(LDLIBS)

ttt_viz: ttt_viz.c $(COMMON)
	$(CC) $(CFLAGS) -o $@ ttt_viz.c $(COMMON) $(LDLIBS)

# SHORTCUTS
test: test_builder
	./test_builder

run: experiments tictactoe
	./experiments
	./tictactoe

csv: experiments
	./experiments --csv

viz: ttt_viz
	./ttt_viz
	dot -Tpng ttt_chain.dot -o ttt_chain.png

clean:
	rm -f *.o test_builder experiments tictactoe ttt_viz
	rm -f ttt_chain.dot ttt_chain.png ttt_tree.dot ttt_tree.png

.PHONY: all test run csv viz clean
