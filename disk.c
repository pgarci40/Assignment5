#include <stdio.h>
#include <stdlib.h>
#include "disk.h"
#include <math.h>

#define MAX_DISKS 16

typedef struct {
    FILE *file;
    long size;
    int used;
} Disk;

Disk diskTable[MAX_DISKS] = {0};

int openDisk(char *filename, int nBytes){
    //verify nBytes is acceptable
    if(filename == NULL || nBytes < 0){
        return -1;
    }

    int tableEntrySlot = -1;
    for(int i = 0; i < MAX_DISKS; i++){
        if (!diskTable[i].used){
            tableEntrySlot = i;
            break;
        }
    }
    if(tableEntrySlot == -1){
        return -1;
    }

    FILE * file;
    long diskSize;

    if(nBytes == 0){
        file = fopen(filename, "rb+");
        if (file == NULL){
            return -1;
        }

        if(fseek(file, 0, SEEK_END) != 0){
            fclose(file);
            return -1;
        }
        diskSize = ftell(file);

        if(diskSize < BLOCKSIZE || diskSize % BLOCKSIZE != 0){
            fclose(file);
            return -1;
        }     
    }
    else{
        diskSize = (nBytes / BLOCKSIZE) * BLOCKSIZE;
        if (diskSize < BLOCKSIZE){
            return -1;
        }

        file = fopen(filename, "wb+");
        if(file == NULL){
            return -1;
        }

        if(ftruncate(fileno(file), diskSize) != 0){
            fclose(file);
            return -1;
        }

        diskTable[tableEntrySlot].file = file;
        diskTable[tableEntrySlot].size = diskSize;
        diskTable[tableEntrySlot].used = 1;

        return tableEntrySlot;
    }

}

int readBlock(int disk, int bNum, void *block){
    if(disk < 0 || disk >= MAX_DISKS || !diskTable[disk].used || diskTable[disk].file == NULL || block == NULL){
        return -1;
    }

    if (bNum < 0 || (long)bNum >= diskTable[disk].size / BLOCKSIZE){
        return -2;
    }

    long offset = (long)bNum * BLOCKSIZE;

    if(fseek(diskTable[disk].file, offset, SEEK_SET) != 0){
        return -1;
    }

    if(fread(diskTable[disk].file, 1, BLOCKSIZE, diskTable[disk].file) != BLOCKSIZE){
        return -1;
    }
    return 0;
}

int writeBlock(int disk, int bNum, void *block){
    if(disk < 0 || disk >= MAX_DISKS || !diskTable[disk].used || diskTable[disk].file == NULL || block == NULL){
        return -1;
    }

    if (bNum < 0 || (long)bNum >= diskTable[disk].size / BLOCKSIZE){
        return -1;
    }

    long offset = (long)bNum * BLOCKSIZE;

    if(fseek(diskTable[disk].file, offset, SEEK_SET) != 0){
        return -1;
    }

    if(fwrite(block, 1, BLOCKSIZE, diskTable[disk].file) != BLOCKSIZE){
        return -1;
    }
    return 0;

}

int closeDisk(int disk){
    if(disk < 0 || disk >= MAX_DISKS || !diskTable[disk].used || diskTable[disk].file == NULL){
        return -1;
    }
    int closeFile = fclose(diskTable[disk].file);

    diskTable[disk].file = NULL;
    diskTable[disk].size = 0;
    diskTable[disk].used = 0;

    if(closeFile == 0){
        return 0;
    }
    else{
        return -1;
    }
}
