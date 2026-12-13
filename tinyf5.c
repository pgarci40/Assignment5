#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include "tinyf5.h"
#include "disk.h"


#define MAX_OPEN_FILES 256

int mountedDisk = -1;

typedef struct {
    int inUse;
    int inodeBlock;
    int fp;
} OpenFileEntry;

OpenFileEntry resourceTable[MAX_OPEN_FILES] = {0};

int tfs_mkfs(char *filename, int nBytes){
    if(filename == NULL || nBytes <= 0){
        return -1;
    }

    int numBlocks = nBytes / BLOCKSIZE;
    if (numBlocks < 3 || numBlocks > 255){
        return -1;
    }

    int disk = openDisk(filename, nBytes);
    if(disk < 0){
        return -1;
    }

    unsigned char superblock[BLOCKSIZE] = {0};
    superblock[0] = 1;
    superblock[1] = 0x44;
    superblock[4] = 1;
    superblock[5] = 2;

    if(writeBlock(disk, 0, superblock) < 0){
        closeDisk(disk);
        return -1;
    }

    unsigned char root[BLOCKSIZE] = {0};
    root[0] = 2;
    root[1] = 0x44;

    if(writeBlock(disk, 1, root) < 0){
        closeDisk(disk);
        return -1;
    }

    for(int i = 2; i < numBlocks; i++){
        unsigned char freeBlock[BLOCKSIZE] = {0};
        freeBlock[0] = 4;
        freeBlock[1] = 0x44;

        if(i + 1 < numBlocks){
            freeBlock[2] = (unsigned char)(i + 1);
        }
        else{
            freeBlock[2] = 0xFF;
        }

        if(writeBlock(disk, i , freeBlock) < 0){
            closeDisk(disk);
            return -1;
        }
    }
    return closeDisk(disk);

}
//mounts a tinyf5 file system lcoated within diskname
//verify the file system is the correct type, only one file system mayb be mounted at a time
int tfs_mount(char *diskname){

    if(diskname == NULL || mountedDisk != -1){
        return -1;
    }

    int disk = openDisk(diskname, 0);

    if(disk < 0){
        return -1;
    }

    unsigned char superblock[BLOCKSIZE] = {0};

    if (readBlock(disk, 0, superblock) < 0){
        closeDisk(disk);
        return -1;
    }
    if(superblock[0] != 1 || superblock[1] != 0x44){
        closeDisk(disk);
        return -1;
    }

    mountedDisk = disk;
    return 0;
}
int tfs_unmount(void){
    if(mountedDisk == -1){
        return -1;
    }

    int unmountDisk = closeDisk(mountedDisk);
    mountedDisk = -1;
    return unmountDisk;
}

int findOrCreateInode(char *name){
    if (name == NULL || mountedDisk == -1){
        return -1;
    }

    size_t nameLength = strlen(name);
    if(nameLength == 0 || nameLength > 10){
        return -1;
    }

    for(size_t i = 0; i < nameLength; i++){
        if(!isalnum((unsigned char)name[i])){
            return -1;
        }
    }
    unsigned char superblock[BLOCKSIZE] = {0};
    if(readBlock(mountedDisk, 0, superblock) < 0){
        return -1;
    }
    int rootBlockNum = superblock[4];
    unsigned char root[BLOCKSIZE] = {0};
    if(readBlock(mountedDisk, rootBlockNum, root) < 0){
        return -1;
    }
    int currentBlock = root[2];
    for (int count = 0; currentBlock != 0xFF && count < 255; count++){
        unsigned char inode[BLOCKSIZE] = {0};

        if(readBlock(mountedDisk, currentBlock, superblock) < 0 || inode[0] != 2 || inode[1] != 0x44){
            return -1;
        }

        if(strncmp((char *)&inode[4], name, 10) == 0){
            return currentBlock;
        }

        currentBlock = inode[2];
    }

    int newInode = superblock[5];
    if(newInode == 0xFF){
        return -1;
    }

    unsigned char freeBlock[BLOCKSIZE] = {0};
    if(readBlock(mountedDisk, newInode, freeBlock) < 0 || freeBlock[0] != 4 || freeBlock[1] != 0x44){
        return -1;
    }
    
    unsigned char newInodeA[BLOCKSIZE] = {0};
    newInodeA[0] = 2;
    newInodeA[1] = 0x44;
    newInodeA[2] = root[2];
    memcpy(&newInodeA[4], name, nameLength);
    newInodeA[18] =0xFF;

    root[2] = (unsigned char)newInode;
    superblock[5] = freeBlock[5];

    if(writeBlock(mountedDisk, newInode, newInodeA) < 0){
        return -1;
    }
    if(writeBlock(mountedDisk, rootBlockNum, root) < 0){
        return -1;
    }
    if(writeBlock(mountedDisk, 0, superblock)<  0){
        return -1;
    }

    return newInode;

}

fielDescriptor tfs_openFile(char *name){
    if(name == NULL || mountedDisk == -1){
        return -1;
    }

    int freeSlot = -1;
    for (int i = 0; i < MAX_OPEN_FILES; i++){
        if(resourceTable[i].inUse == 0){
            freeSlot = i;
            break;
        }
    }
    if(freeSlot == -1){
        return -1;
    }

    int inodeBlock = findOrCreateInode(name);
    if(inodeBlock < 0){
        return -1;
    }
    
    resourceTable[freeSlot].inUse = 1;
}

int tfs_closeFile(fielDescriptor FD){
    if(mountedDisk == -1){
        return -1;
    }
    if(FD < 0){
        return -1;
    }
    if(FD >= MAX_OPEN_FILES){
        return -1;
    }
    if(resourceTable[FD].inUse == 0){
        return -1;
    }
    resourceTable[FD].inUse = 0;
    resourceTable[FD].inodeBlock = -1;
    resourceTable[FD].fp = 0;

    return 0;

}