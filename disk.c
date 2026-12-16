#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "disk.h"
#include "tinyFS_errno.h"

#define MAX_DISKS 16

typedef struct {
    FILE *file;
    long size;
    int used;
} Disk;

static Disk diskTable[MAX_DISKS] = {0};

static int validDisk(int disk){
    return disk >= 0 && disk < MAX_DISKS && diskTable[disk].used && diskTable[disk].file != NULL;
}

int openDisk(char *filename, int nBytes){
    // verify arguments are acceptable
    if(filename == NULL || nBytes < 0){
        return EDISK_OPEN;
    }

    int tableEntrySlot = -1;
    for(int i = 0; i < MAX_DISKS; i++){
        if (!diskTable[i].used){
            tableEntrySlot = i;
            break;
        }
    }
    if(tableEntrySlot == -1){
        return EDISK_OPEN;
    }

    FILE *file;
    long diskSize;

    if(nBytes == 0){
        // open an existing disk, content must not be overwritten
        file = fopen(filename, "rb+");
        if (file == NULL){
            return EDISK_OPEN;
        }

        if(fseek(file, 0, SEEK_END) != 0){
            fclose(file);
            return EDISK_IO;
        }
        diskSize = ftell(file);

        if(diskSize < BLOCKSIZE){
            fclose(file);
            return EDISK_SIZE;
        }
        // ignore any trailing partial block
        diskSize = (diskSize / BLOCKSIZE) * BLOCKSIZE;
    }
    else{
        diskSize = ((long)nBytes / BLOCKSIZE) * BLOCKSIZE;
        if (diskSize < BLOCKSIZE){
            return EDISK_SIZE;
        }

        file = fopen(filename, "wb+");
        if(file == NULL){
            return EDISK_OPEN;
        }

        if(ftruncate(fileno(file), diskSize) != 0){
            fclose(file);
            return EDISK_IO;
        }
    }

    diskTable[tableEntrySlot].file = file;
    diskTable[tableEntrySlot].size = diskSize;
    diskTable[tableEntrySlot].used = 1;

    return tableEntrySlot;
}

int readBlock(int disk, int bNum, void *block){
    if(!validDisk(disk) || block == NULL){
        return EDISK_BADDISK;
    }

    if (bNum < 0 || (long)bNum >= diskTable[disk].size / BLOCKSIZE){
        return EDISK_BADBLOCK;
    }

    long offset = (long)bNum * BLOCKSIZE;

    if(fseek(diskTable[disk].file, offset, SEEK_SET) != 0){
        return EDISK_IO;
    }

    if(fread(block, 1, BLOCKSIZE, diskTable[disk].file) != BLOCKSIZE){
        return EDISK_IO;
    }
    return 0;
}

int writeBlock(int disk, int bNum, void *block){
    if(!validDisk(disk) || block == NULL){
        return EDISK_BADDISK;
    }

    if (bNum < 0 || (long)bNum >= diskTable[disk].size / BLOCKSIZE){
        return EDISK_BADBLOCK;
    }

    long offset = (long)bNum * BLOCKSIZE;

    if(fseek(diskTable[disk].file, offset, SEEK_SET) != 0){
        return EDISK_IO;
    }

    if(fwrite(block, 1, BLOCKSIZE, diskTable[disk].file) != BLOCKSIZE){
        return EDISK_IO;
    }
    if(fflush(diskTable[disk].file) != 0){
        return EDISK_IO;
    }
    return 0;
}

int closeDisk(int disk){
    if(!validDisk(disk)){
        return EDISK_BADDISK;
    }
    int closeFile = fclose(diskTable[disk].file);

    diskTable[disk].file = NULL;
    diskTable[disk].size = 0;
    diskTable[disk].used = 0;

    return closeFile == 0 ? 0 : EDISK_IO;
}

int diskNumBlocks(int disk){
    if(!validDisk(disk)){
        return EDISK_BADDISK;
    }
    return (int)(diskTable[disk].size / BLOCKSIZE);
}
