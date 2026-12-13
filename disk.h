// disk emulator (block device emulator)
#ifndef DISK_H
#define DISK_H
// Blocksize = size of a disk block in bytes
#define BLOCKSIZE 256

//openDisk() -- opens or creates simulated disk
int openDisk(char *filename, int nBytes);
//readBlock() -- reads one block from disk
int readBlock(int disk, int bNum, void *block);
//writeBlock() -- writes one block to disk
int writeBlock(int disk, int bNum, void *block);
//closeDisk() -- close simualted disk
int closeDisk(int disk);


#endif