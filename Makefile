CC = gcc
CFLAGS = -Wall -Wextra -g

all: tinyfs

tinyfs: tinyf5.o disk.o
	$(CC) $(CFLAGS) -o $@ $^

tinyf5.o: tinyf5.c tinyf5.h disk.h
	$(CC) $(CFLAGS) -c tinyf5.c

disk.o: disk.c disk.h
	$(CC) $(CFLAGS) -c disk.c

clean:
	rm -f *.o tinyfs

.PHONY: all clean
