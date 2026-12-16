// TinyFS: simple file system on top of the disk emulator
#ifndef TINYFS_H
#define TINYFS_H

/* The default size of the disk and file system block */
#ifndef BLOCKSIZE
#define BLOCKSIZE 256
#endif
/* Your program should use a 10240 Byte disk size giving you 40 blocks
   total. This is a default size. You must be able to support different
   possible values */
#define DEFAULT_DISK_SIZE 10240
/* use this name for a default emulated disk file name */
#define DEFAULT_DISK_NAME "tinyFSDisk"
/* use as a special type to keep track of files */
typedef int fileDescriptor;

/* ---- core interface ---- */
int tfs_mkfs(char *filename, int nBytes);
int tfs_mount(char *diskname);
int tfs_unmount(void);

fileDescriptor tfs_openFile(char *name);
int tfs_closeFile(fileDescriptor FD);
int tfs_writeFile(fileDescriptor FD, char *buffer, int size);
int tfs_deleteFile(fileDescriptor FD);
int tfs_readByte(fileDescriptor FD, char *buffer);
int tfs_seek(fileDescriptor FD, int offset);

/* ---- additional required interface ---- */
int tfs_displayFragments(void);
int tfs_defrag(void);
int tfs_rename(fileDescriptor FD, char *newName);
int tfs_readdir(void);

/* ---- extra credit: hierarchical directories ---- */
int tfs_createDir(char *dirName);
int tfs_removeDir(char *dirName);
int tfs_removeAll(char *dirName);

#endif
