// simple file system
#ifndef TINYF5_H
#define TINYF5_H

#define BLOCKSSIZE 256
#define DEFAULT_DISK_SIZE 10240
#define DEFAULT_DISK_NAME "tinyFDisk"

typedef int fielDescriptor;

int tfs_mkfs(char *filename, int nBytes);
int tfs_mount(char *diskname);
int tfs_unmount(void);

fielDescriptor tfs_openFile(char *name);

int tfs_closeFile(fielDescriptor FD);

int tfs_writeFile(fielDescriptor FD, char *buffer, int size);

int tfs_deleteFile(fielDescriptor FD);

int tfs_readByte(fielDescriptor FD, char *buffer);

int tfs_seek(fielDescriptor FD, int offset);

#endif