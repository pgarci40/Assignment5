CC = gcc
CFLAGS = -Wall -Wextra -std=gnu99 -g
PROG = tinyFSDemo
OBJS = tinyFSDemo.o tinyFS.o disk.o

all: $(PROG)

$(PROG): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

tinyFSDemo.o: tinyFSDemo.c tinyFS.h tinyFS_errno.h disk.h
	$(CC) $(CFLAGS) -c tinyFSDemo.c

tinyFS.o: tinyFS.c tinyFS.h tinyFS_errno.h disk.h
	$(CC) $(CFLAGS) -c tinyFS.c

disk.o: disk.c disk.h tinyFS_errno.h
	$(CC) $(CFLAGS) -c disk.c

clean:
	rm -f *.o $(PROG) tinyFSDisk

.PHONY: all clean
