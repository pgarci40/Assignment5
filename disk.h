// disk emulator (block device emulator)
#ifndef DISK_H
#define DISK_H

// BLOCKSIZE = size of a disk block in bytes
#ifndef BLOCKSIZE
#define BLOCKSIZE 256
#endif

// openDisk() -- opens or creates an emulated disk; returns disk number or error
int openDisk(char *filename, int nBytes);
// readBlock() -- reads one block from disk
int readBlock(int disk, int bNum, void *block);
// writeBlock() -- writes one block to disk
int writeBlock(int disk, int bNum, void *block);
// closeDisk() -- closes emulated disk
int closeDisk(int disk);
// diskNumBlocks() -- number of blocks on an open disk (helper)
int diskNumBlocks(int disk);

#endif
