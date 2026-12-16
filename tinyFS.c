#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include "tinyFS.h"
#include "tinyFS_errno.h"
#include "disk.h"

/*
 * On-disk layout (every block: [0] type, [1] 0x44 magic, [2] link, [3] 0)
 *
 *   Superblock (type 1, block 0): [4] root inode block, [5] head of free list
 *   Inode      (type 2):          [2]  next sibling in parent directory
 *                                 [4..14] name (NUL-terminated, <= 10 chars)
 *                                 [15] 1 if directory, 0 if regular file
 *                                 [16] first data block (file) / first child (dir)
 *                                 [17] parent directory inode
 *                                 [18..21] file size in bytes (little endian)
 *   Data       (type 3):          [2] next data block, [4..255] file content
 *   Free       (type 4):          [2] next free block
 *
 * A link value of 0 means "none": block 0 is always the superblock, so it can
 * never be the target of a link. Links are one byte, so a disk may have at most
 * 256 blocks. The root directory is the inode in block 1, named "/".
 */

#define MAGIC 0x44
#define TYPE_SUPER 1
#define TYPE_INODE 2
#define TYPE_DATA  3
#define TYPE_FREE  4

#define SB_ROOT  4
#define SB_FREE  5

#define LINK      2
#define IN_NAME   4
#define IN_ISDIR  15
#define IN_FIRST  16
#define IN_PARENT 17
#define IN_SIZE   18

#define DATA_START   4
#define DATA_PER_BLK (BLOCKSIZE - DATA_START)

#define ROOT_BLOCK 1
#define MAX_NAME   10
#define MAX_BLOCKS 256
#define MAX_PATH   256
#define MAX_OPEN_FILES 256

typedef unsigned char Block[BLOCKSIZE];

static int mountedDisk = -1;
static int numBlocks = 0;

typedef struct {
    int inUse;
    int inodeBlock;
    int fp;
} OpenFileEntry;

static OpenFileEntry resourceTable[MAX_OPEN_FILES] = {{0}};

/* ------------------------------------------------------------------ */
/* small helpers                                                       */
/* ------------------------------------------------------------------ */

static int rd(int b, void *buf){ return readBlock(mountedDisk, b, buf); }
static int wr(int b, void *buf){ return writeBlock(mountedDisk, b, buf); }

static int getSize(const unsigned char *inode){
    return inode[IN_SIZE] | (inode[IN_SIZE + 1] << 8) |
           (inode[IN_SIZE + 2] << 16) | (inode[IN_SIZE + 3] << 24);
}

static void setSize(unsigned char *inode, int size){
    inode[IN_SIZE]     = size & 0xFF;
    inode[IN_SIZE + 1] = (size >> 8) & 0xFF;
    inode[IN_SIZE + 2] = (size >> 16) & 0xFF;
    inode[IN_SIZE + 3] = (size >> 24) & 0xFF;
}

static void initBlock(unsigned char *b, int type){
    memset(b, 0, BLOCKSIZE);
    b[0] = (unsigned char)type;
    b[1] = MAGIC;
}

static int validName(const char *name){
    if(name == NULL){
        return 0;
    }
    size_t len = strlen(name);
    if(len == 0 || len > MAX_NAME){
        return 0;
    }
    for(size_t i = 0; i < len; i++){
        if(!isalnum((unsigned char)name[i])){
            return 0;
        }
    }
    return 1;
}

static int validFD(fileDescriptor FD){
    return mountedDisk != -1 && FD >= 0 && FD < MAX_OPEN_FILES && resourceTable[FD].inUse;
}

/* pop a block off the free list; caller is responsible for writing it */
static int allocBlock(void){
    Block sb, fb;
    int r;
    if((r = rd(0, sb)) < 0) return r;
    int head = sb[SB_FREE];
    if(head == 0){
        return ENO_SPACE;
    }
    if((r = rd(head, fb)) < 0) return r;
    if(fb[0] != TYPE_FREE || fb[1] != MAGIC){
        return EBAD_FS;
    }
    sb[SB_FREE] = fb[LINK];
    if((r = wr(0, sb)) < 0) return r;
    return head;
}

/* push a block back onto the free list */
static int releaseBlock(int b){
    Block sb, fb;
    int r;
    if((r = rd(0, sb)) < 0) return r;
    initBlock(fb, TYPE_FREE);
    fb[LINK] = sb[SB_FREE];
    if((r = wr(b, fb)) < 0) return r;
    sb[SB_FREE] = (unsigned char)b;
    return wr(0, sb);
}

static int countFree(void){
    Block sb, fb;
    int r;
    if((r = rd(0, sb)) < 0) return r;
    int count = 0;
    for(int cur = sb[SB_FREE]; cur != 0 && count < numBlocks; count++){
        if((r = rd(cur, fb)) < 0) return r;
        cur = fb[LINK];
    }
    return count;
}

/* free a chain of data blocks linked through byte 2 */
static int freeChain(int first){
    Block b;
    int r, count = 0;
    for(int cur = first; cur != 0 && count < numBlocks; count++){
        if((r = rd(cur, b)) < 0) return r;
        int next = b[LINK];
        if((r = releaseBlock(cur)) < 0) return r;
        cur = next;
    }
    return 0;
}

static int chainLength(int first){
    Block b;
    int r, count = 0;
    for(int cur = first; cur != 0 && count < numBlocks; count++){
        if((r = rd(cur, b)) < 0) return r;
        cur = b[LINK];
    }
    return count;
}

/* close every FD that refers to an inode that is being removed */
static void invalidateFDs(int inodeBlock){
    for(int i = 0; i < MAX_OPEN_FILES; i++){
        if(resourceTable[i].inUse && resourceTable[i].inodeBlock == inodeBlock){
            resourceTable[i].inUse = 0;
            resourceTable[i].inodeBlock = -1;
            resourceTable[i].fp = 0;
        }
    }
}

/* ------------------------------------------------------------------ */
/* directory helpers                                                   */
/* ------------------------------------------------------------------ */

/* find a child called name inside directory dir; returns inode block or ENOT_FOUND */
static int findChild(int dir, const char *name){
    Block d, in;
    int r;
    if((r = rd(dir, d)) < 0) return r;
    int count = 0;
    for(int cur = d[IN_FIRST]; cur != 0 && count < numBlocks; count++){
        if((r = rd(cur, in)) < 0) return r;
        if(in[0] != TYPE_INODE || in[1] != MAGIC) return EBAD_FS;
        if(strncmp((char *)&in[IN_NAME], name, MAX_NAME + 1) == 0){
            return cur;
        }
        cur = in[LINK];
    }
    return ENOT_FOUND;
}

/* remove inode from its parent's child list (does not free it) */
static int unlinkChild(int dir, int inode){
    Block d, in, prev;
    int r;
    if((r = rd(dir, d)) < 0) return r;
    if((r = rd(inode, in)) < 0) return r;
    if(d[IN_FIRST] == inode){
        d[IN_FIRST] = in[LINK];
        return wr(dir, d);
    }
    int count = 0;
    for(int cur = d[IN_FIRST]; cur != 0 && count < numBlocks; count++){
        if((r = rd(cur, prev)) < 0) return r;
        if(prev[LINK] == inode){
            prev[LINK] = in[LINK];
            return wr(cur, prev);
        }
        cur = prev[LINK];
    }
    return ENOT_FOUND;
}

/* allocate a new inode called name inside directory parent */
static int createInode(int parent, const char *name, int isDir){
    Block d, in;
    int r;
    int newInode = allocBlock();
    if(newInode < 0) return newInode;
    if((r = rd(parent, d)) < 0) return r;

    initBlock(in, TYPE_INODE);
    in[LINK] = d[IN_FIRST];
    memcpy(&in[IN_NAME], name, strlen(name));
    in[IN_ISDIR] = (unsigned char)(isDir ? 1 : 0);
    in[IN_FIRST] = 0;
    in[IN_PARENT] = (unsigned char)parent;
    setSize(in, 0);
    if((r = wr(newInode, in)) < 0) return r;

    d[IN_FIRST] = (unsigned char)newInode;
    if((r = wr(parent, d)) < 0) return r;
    return newInode;
}

/*
 * Split a path into its parent directory inode and final component.
 * "file1" and "/file1" both live in the root (backwards compatible).
 * "/a/b/file" requires that /a and /a/b already exist and are directories.
 * The path "/" yields parent = root and an empty leaf.
 */
static int resolvePath(const char *path, int *parent, char *leaf){
    if(path == NULL) return EBAD_ARG;
    size_t len = strlen(path);
    if(len == 0 || len >= MAX_PATH) return EBAD_NAME;

    char copy[MAX_PATH];
    strcpy(copy, path);
    char *p = copy;
    if(*p == '/') p++;

    *parent = ROOT_BLOCK;
    leaf[0] = '\0';
    if(*p == '\0') return 0;   /* the root itself */

    Block in;
    int r;
    for(;;){
        char *slash = strchr(p, '/');
        if(slash != NULL) *slash = '\0';
        if(!validName(p)) return EBAD_NAME;
        if(slash == NULL){
            strcpy(leaf, p);
            return 0;
        }
        /* intermediate component: must be an existing directory */
        int child = findChild(*parent, p);
        if(child < 0) return child;
        if((r = rd(child, in)) < 0) return r;
        if(!in[IN_ISDIR]) return ENOT_DIR;
        *parent = child;
        p = slash + 1;
    }
}

/* resolve a path all the way to an inode block */
static int lookupPath(const char *path){
    int parent;
    char leaf[MAX_PATH];
    int r = resolvePath(path, &parent, leaf);
    if(r < 0) return r;
    if(leaf[0] == '\0') return ROOT_BLOCK;
    return findChild(parent, leaf);
}

/* ------------------------------------------------------------------ */
/* core interface                                                      */
/* ------------------------------------------------------------------ */

int tfs_mkfs(char *filename, int nBytes){
    if(filename == NULL || nBytes <= 0){
        return EBAD_ARG;
    }

    int blocks = nBytes / BLOCKSIZE;
    if (blocks < 3 || blocks > MAX_BLOCKS){
        return EDISK_SIZE;
    }

    int disk = openDisk(filename, nBytes);
    if(disk < 0){
        return disk;
    }

    Block superblock;
    initBlock(superblock, TYPE_SUPER);
    superblock[SB_ROOT] = ROOT_BLOCK;
    superblock[SB_FREE] = 2;   /* first free block */

    if(writeBlock(disk, 0, superblock) < 0){
        closeDisk(disk);
        return EDISK_IO;
    }

    Block root;
    initBlock(root, TYPE_INODE);
    root[IN_NAME] = '/';
    root[IN_ISDIR] = 1;
    root[IN_PARENT] = 0;

    if(writeBlock(disk, ROOT_BLOCK, root) < 0){
        closeDisk(disk);
        return EDISK_IO;
    }

    /* every other block goes on the free list, chained through byte 2 */
    for(int i = 2; i < blocks; i++){
        Block freeBlock;
        initBlock(freeBlock, TYPE_FREE);
        freeBlock[LINK] = (i + 1 < blocks) ? (unsigned char)(i + 1) : 0;

        if(writeBlock(disk, i, freeBlock) < 0){
            closeDisk(disk);
            return EDISK_IO;
        }
    }
    return closeDisk(disk);
}

// mounts a TinyFS file system located within diskname.
// Verifies the file system is the correct type; only one may be mounted at a time.
int tfs_mount(char *diskname){
    if(diskname == NULL){
        return EBAD_ARG;
    }
    if(mountedDisk != -1){
        return EALREADY_MOUNTED;
    }

    int disk = openDisk(diskname, 0);
    if(disk < 0){
        return disk;
    }

    int blocks = diskNumBlocks(disk);
    if(blocks < 3 || blocks > MAX_BLOCKS){
        closeDisk(disk);
        return EBAD_FS;
    }

    /* every block must carry the magic number and a valid type */
    Block b;
    for(int i = 0; i < blocks; i++){
        if(readBlock(disk, i, b) < 0){
            closeDisk(disk);
            return EDISK_IO;
        }
        int okType = (i == 0) ? (b[0] == TYPE_SUPER) : (b[0] >= TYPE_INODE && b[0] <= TYPE_FREE);
        if(b[1] != MAGIC || !okType || (i == 0 && b[SB_ROOT] != ROOT_BLOCK)){
            closeDisk(disk);
            return EBAD_FS;
        }
    }

    mountedDisk = disk;
    numBlocks = blocks;
    memset(resourceTable, 0, sizeof(resourceTable));
    return TFS_SUCCESS;
}

int tfs_unmount(void){
    if(mountedDisk == -1){
        return ENOT_MOUNTED;
    }

    memset(resourceTable, 0, sizeof(resourceTable));
    int r = closeDisk(mountedDisk);
    mountedDisk = -1;
    numBlocks = 0;
    return r;
}

fileDescriptor tfs_openFile(char *name){
    if(name == NULL){
        return EBAD_ARG;
    }
    if(mountedDisk == -1){
        return ENOT_MOUNTED;
    }

    int freeSlot = -1;
    for (int i = 0; i < MAX_OPEN_FILES; i++){
        if(resourceTable[i].inUse == 0){
            freeSlot = i;
            break;
        }
    }
    if(freeSlot == -1){
        return ETOO_MANY_OPEN;
    }

    int parent;
    char leaf[MAX_PATH];
    int r = resolvePath(name, &parent, leaf);
    if(r < 0) return r;
    if(leaf[0] == '\0') return EIS_DIR;   /* "/" */

    int inodeBlock = findChild(parent, leaf);
    if(inodeBlock == ENOT_FOUND){
        inodeBlock = createInode(parent, leaf, 0);
    }
    if(inodeBlock < 0){
        return inodeBlock;
    }

    Block in;
    if((r = rd(inodeBlock, in)) < 0) return r;
    if(in[IN_ISDIR]) return EIS_DIR;

    resourceTable[freeSlot].inUse = 1;
    resourceTable[freeSlot].inodeBlock = inodeBlock;
    resourceTable[freeSlot].fp = 0;
    return freeSlot;
}

int tfs_closeFile(fileDescriptor FD){
    if(mountedDisk == -1){
        return ENOT_MOUNTED;
    }
    if(!validFD(FD)){
        return EBAD_FD;
    }
    resourceTable[FD].inUse = 0;
    resourceTable[FD].inodeBlock = -1;
    resourceTable[FD].fp = 0;

    return TFS_SUCCESS;
}

int tfs_writeFile(fileDescriptor FD, char *buffer, int size){
    if(mountedDisk == -1) return ENOT_MOUNTED;
    if(!validFD(FD)) return EBAD_FD;
    if(size < 0 || (buffer == NULL && size > 0)) return EBAD_ARG;

    int inodeBlock = resourceTable[FD].inodeBlock;
    Block in;
    int r;
    if((r = rd(inodeBlock, in)) < 0) return r;

    /* make sure the new content fits before destroying the old content */
    int needed = (size + DATA_PER_BLK - 1) / DATA_PER_BLK;
    int freeNow = countFree();
    if(freeNow < 0) return freeNow;
    int oldLen = chainLength(in[IN_FIRST]);
    if(oldLen < 0) return oldLen;
    if(needed > freeNow + oldLen) return ENO_SPACE;

    if((r = freeChain(in[IN_FIRST])) < 0) return r;

    int blocks[MAX_BLOCKS];
    for(int i = 0; i < needed; i++){
        blocks[i] = allocBlock();
        if(blocks[i] < 0) return blocks[i];
    }

    for(int i = 0; i < needed; i++){
        Block data;
        initBlock(data, TYPE_DATA);
        data[LINK] = (i + 1 < needed) ? (unsigned char)blocks[i + 1] : 0;
        int offset = i * DATA_PER_BLK;
        int chunk = size - offset < DATA_PER_BLK ? size - offset : DATA_PER_BLK;
        memcpy(&data[DATA_START], buffer + offset, chunk);
        if((r = wr(blocks[i], data)) < 0) return r;
    }

    in[IN_FIRST] = needed > 0 ? (unsigned char)blocks[0] : 0;
    setSize(in, size);
    if((r = wr(inodeBlock, in)) < 0) return r;

    resourceTable[FD].fp = 0;
    return TFS_SUCCESS;
}

int tfs_deleteFile(fileDescriptor FD){
    if(mountedDisk == -1) return ENOT_MOUNTED;
    if(!validFD(FD)) return EBAD_FD;

    int inodeBlock = resourceTable[FD].inodeBlock;
    Block in;
    int r;
    if((r = rd(inodeBlock, in)) < 0) return r;

    if((r = freeChain(in[IN_FIRST])) < 0) return r;
    if((r = unlinkChild(in[IN_PARENT], inodeBlock)) < 0) return r;
    if((r = releaseBlock(inodeBlock)) < 0) return r;

    invalidateFDs(inodeBlock);
    return TFS_SUCCESS;
}

int tfs_readByte(fileDescriptor FD, char *buffer){
    if(mountedDisk == -1) return ENOT_MOUNTED;
    if(!validFD(FD)) return EBAD_FD;
    if(buffer == NULL) return EBAD_ARG;

    Block in, data;
    int r;
    if((r = rd(resourceTable[FD].inodeBlock, in)) < 0) return r;

    int fp = resourceTable[FD].fp;
    if(fp >= getSize(in)){
        return EEOF;
    }

    int cur = in[IN_FIRST];
    for(int i = 0; i < fp / DATA_PER_BLK; i++){
        if((r = rd(cur, data)) < 0) return r;
        cur = data[LINK];
        if(cur == 0) return EBAD_FS;
    }
    if((r = rd(cur, data)) < 0) return r;

    *buffer = (char)data[DATA_START + fp % DATA_PER_BLK];
    resourceTable[FD].fp++;
    return TFS_SUCCESS;
}

int tfs_seek(fileDescriptor FD, int offset){
    if(mountedDisk == -1) return ENOT_MOUNTED;
    if(!validFD(FD)) return EBAD_FD;

    Block in;
    int r;
    if((r = rd(resourceTable[FD].inodeBlock, in)) < 0) return r;
    if(offset < 0 || offset > getSize(in)){
        return EBAD_OFFSET;
    }
    resourceTable[FD].fp = offset;
    return TFS_SUCCESS;
}

/* ------------------------------------------------------------------ */
/* additional required interface                                       */
/* ------------------------------------------------------------------ */

/* Prints a map of every block: S = superblock, I = inode, D = data, . = free */
int tfs_displayFragments(void){
    if(mountedDisk == -1) return ENOT_MOUNTED;

    Block b;
    int r, freeCount = 0;
    printf("Block map (S=superblock, I=inode, D=data, .=free):\n");
    for(int i = 0; i < numBlocks; i++){
        if(i % 10 == 0) printf("  %3d: ", i);
        if((r = rd(i, b)) < 0) return r;
        char c = '?';
        switch(b[0]){
            case TYPE_SUPER: c = 'S'; break;
            case TYPE_INODE: c = 'I'; break;
            case TYPE_DATA:  c = 'D'; break;
            case TYPE_FREE:  c = '.'; freeCount++; break;
        }
        printf("%c ", c);
        if(i % 10 == 9 || i == numBlocks - 1) printf("\n");
    }
    printf("  %d of %d blocks free\n", freeCount, numBlocks);
    return TFS_SUCCESS;
}

/* Moves every used block to the front so all free blocks are contiguous at the end */
int tfs_defrag(void){
    if(mountedDisk == -1) return ENOT_MOUNTED;

    static Block oldImg[MAX_BLOCKS], newImg[MAX_BLOCKS];
    int map[MAX_BLOCKS];
    int r, used = 0;

    for(int i = 0; i < numBlocks; i++){
        if((r = rd(i, oldImg[i])) < 0) return r;
        map[i] = (oldImg[i][0] != TYPE_FREE) ? used++ : -1;
    }
#define REMAP(x) ((x) == 0 ? 0 : (unsigned char)map[(x)])

    for(int i = 0; i < numBlocks; i++){
        if(map[i] < 0) continue;
        unsigned char *nb = newImg[map[i]];
        memcpy(nb, oldImg[i], BLOCKSIZE);
        switch(nb[0]){
            case TYPE_SUPER:
                nb[SB_ROOT] = REMAP(nb[SB_ROOT]);
                break;
            case TYPE_INODE:
                nb[LINK] = REMAP(nb[LINK]);
                nb[IN_FIRST] = REMAP(nb[IN_FIRST]);
                nb[IN_PARENT] = REMAP(nb[IN_PARENT]);
                break;
            case TYPE_DATA:
                nb[LINK] = REMAP(nb[LINK]);
                break;
        }
    }
#undef REMAP

    /* rebuild the free list as one contiguous run at the end */
    for(int i = used; i < numBlocks; i++){
        initBlock(newImg[i], TYPE_FREE);
        newImg[i][LINK] = (i + 1 < numBlocks) ? (unsigned char)(i + 1) : 0;
    }
    newImg[0][SB_FREE] = (used < numBlocks) ? (unsigned char)used : 0;

    for(int i = 0; i < numBlocks; i++){
        if((r = wr(i, newImg[i])) < 0) return r;
    }

    /* open files now point at moved inodes */
    for(int i = 0; i < MAX_OPEN_FILES; i++){
        if(resourceTable[i].inUse){
            resourceTable[i].inodeBlock = map[resourceTable[i].inodeBlock];
        }
    }
    return TFS_SUCCESS;
}

int tfs_rename(fileDescriptor FD, char *newName){
    if(mountedDisk == -1) return ENOT_MOUNTED;
    if(!validFD(FD)) return EBAD_FD;
    if(!validName(newName)) return EBAD_NAME;

    int inodeBlock = resourceTable[FD].inodeBlock;
    Block in;
    int r;
    if((r = rd(inodeBlock, in)) < 0) return r;

    int existing = findChild(in[IN_PARENT], newName);
    if(existing >= 0 && existing != inodeBlock) return EEXISTS;

    memset(&in[IN_NAME], 0, MAX_NAME + 1);
    memcpy(&in[IN_NAME], newName, strlen(newName));
    return wr(inodeBlock, in);
}

static int printTree(int dir, int depth){
    Block d, in;
    int r;
    if((r = rd(dir, d)) < 0) return r;
    int count = 0;
    for(int cur = d[IN_FIRST]; cur != 0 && count < numBlocks; count++){
        if((r = rd(cur, in)) < 0) return r;
        printf("  %*s", depth * 2, "");
        if(in[IN_ISDIR]){
            printf("%s/\n", (char *)&in[IN_NAME]);
            if((r = printTree(cur, depth + 1)) < 0) return r;
        }
        else{
            printf("%-10s %6d bytes\n", (char *)&in[IN_NAME], getSize(in));
        }
        cur = in[LINK];
    }
    return TFS_SUCCESS;
}

/* Lists every file and directory on the disk, starting at the root */
int tfs_readdir(void){
    if(mountedDisk == -1) return ENOT_MOUNTED;
    printf("  /\n");
    return printTree(ROOT_BLOCK, 1);
}

/* ------------------------------------------------------------------ */
/* extra credit: hierarchical directories                              */
/* ------------------------------------------------------------------ */

int tfs_createDir(char *dirName){
    if(mountedDisk == -1) return ENOT_MOUNTED;

    int parent;
    char leaf[MAX_PATH];
    int r = resolvePath(dirName, &parent, leaf);
    if(r < 0) return r;
    if(leaf[0] == '\0') return EEXISTS;   /* root always exists */

    r = findChild(parent, leaf);
    if(r >= 0) return EEXISTS;
    if(r != ENOT_FOUND) return r;

    r = createInode(parent, leaf, 1);
    return r < 0 ? r : TFS_SUCCESS;
}

int tfs_removeDir(char *dirName){
    if(mountedDisk == -1) return ENOT_MOUNTED;

    int dir = lookupPath(dirName);
    if(dir < 0) return dir;
    if(dir == ROOT_BLOCK) return EBAD_ARG;

    Block in;
    int r;
    if((r = rd(dir, in)) < 0) return r;
    if(!in[IN_ISDIR]) return ENOT_DIR;
    if(in[IN_FIRST] != 0) return ENOT_EMPTY;

    if((r = unlinkChild(in[IN_PARENT], dir)) < 0) return r;
    return releaseBlock(dir);
}

/* free an inode and everything below it (does not unlink it from its parent) */
static int removeRecursive(int inode){
    Block in, child;
    int r;
    if((r = rd(inode, in)) < 0) return r;
    if(in[IN_ISDIR]){
        int cur = in[IN_FIRST], count = 0;
        while(cur != 0 && count++ < numBlocks){
            if((r = rd(cur, child)) < 0) return r;
            int next = child[LINK];
            if((r = removeRecursive(cur)) < 0) return r;
            cur = next;
        }
    }
    else{
        if((r = freeChain(in[IN_FIRST])) < 0) return r;
        invalidateFDs(inode);
    }
    return releaseBlock(inode);
}

int tfs_removeAll(char *dirName){
    if(mountedDisk == -1) return ENOT_MOUNTED;

    int target = lookupPath(dirName);
    if(target < 0) return target;

    Block in, child;
    int r;
    if(target == ROOT_BLOCK){
        /* "/" empties the root directory but keeps the root itself */
        if((r = rd(ROOT_BLOCK, in)) < 0) return r;
        int cur = in[IN_FIRST], count = 0;
        while(cur != 0 && count++ < numBlocks){
            if((r = rd(cur, child)) < 0) return r;
            int next = child[LINK];
            if((r = removeRecursive(cur)) < 0) return r;
            cur = next;
        }
        if((r = rd(ROOT_BLOCK, in)) < 0) return r;
        in[IN_FIRST] = 0;
        return wr(ROOT_BLOCK, in);
    }

    if((r = rd(target, in)) < 0) return r;
    if((r = unlinkChild(in[IN_PARENT], target)) < 0) return r;
    return removeRecursive(target);
}
