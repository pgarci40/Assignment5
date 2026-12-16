// TinyFS demo: walks through every required function plus the
// hierarchical-directory extra credit, printing what happens at each step.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tinyFS.h"
#include "tinyFS_errno.h"
#include "disk.h"

static void section(const char *title){
    printf("\n==================== %s ====================\n", title);
}

static void check(const char *what, int r){
    printf("  %-48s -> %d%s\n", what, r, r < 0 ? " (error)" : "");
}

/* read a file from its current position to the end with tfs_readByte */
static void dumpFile(const char *label, fileDescriptor fd, int maxShow){
    char c;
    int n = 0;
    printf("  contents of %s: \"", label);
    while(tfs_readByte(fd, &c) == 0){
        if(n < maxShow) putchar(c);
        n++;
    }
    if(n > maxShow) printf("...");
    printf("\" (%d bytes read)\n", n);
}

int main(void){
    section("1. Disk emulator");
    int d = openDisk("demoDisk", 1000);   /* rounds down to 768 bytes = 3 blocks */
    check("openDisk(\"demoDisk\", 1000)", d);
    unsigned char out[BLOCKSIZE], in[BLOCKSIZE];
    memset(out, 'A', BLOCKSIZE);
    check("writeBlock(disk, 2, \"AAAA...\")", writeBlock(d, 2, out));
    check("readBlock(disk, 2, buf)", readBlock(d, 2, in));
    printf("  block round-trip %s\n", memcmp(in, out, BLOCKSIZE) == 0 ? "matches" : "MISMATCH");
    check("readBlock(disk, 3, buf) [past end of disk]", readBlock(d, 3, in));
    check("closeDisk(disk)", closeDisk(d));
    d = openDisk("demoDisk", 0);
    check("re-open existing disk with nBytes = 0", d);
    memset(in, 0, BLOCKSIZE);
    readBlock(d, 2, in);
    printf("  data persisted after reopen: %s\n", memcmp(in, out, BLOCKSIZE) == 0 ? "yes" : "NO");
    closeDisk(d);
    remove("demoDisk");

    section("2. mkfs / mount");
    check("tfs_mkfs(DEFAULT_DISK_NAME, DEFAULT_DISK_SIZE)", tfs_mkfs(DEFAULT_DISK_NAME, DEFAULT_DISK_SIZE));
    check("tfs_mount(DEFAULT_DISK_NAME)", tfs_mount(DEFAULT_DISK_NAME));
    tfs_displayFragments();

    section("3. open / write / read / seek");
    fileDescriptor a = tfs_openFile("fileA");
    fileDescriptor b = tfs_openFile("fileB");
    fileDescriptor c = tfs_openFile("fileC");
    check("tfs_openFile(\"fileA\")", a);
    check("tfs_openFile(\"fileB\")", b);
    check("tfs_openFile(\"fileC\")", c);

    char *msg = "Hello, TinyFS!";
    check("tfs_writeFile(fileA, \"Hello, TinyFS!\")", tfs_writeFile(a, msg, (int)strlen(msg)));
    dumpFile("fileA", a, 100);

    /* 600 bytes spans 3 data blocks (252 bytes of data per block) */
    char big[600];
    for(int i = 0; i < 600; i++) big[i] = (char)('a' + i % 26);
    check("tfs_writeFile(fileB, 600 bytes = 3 blocks)", tfs_writeFile(b, big, 600));
    check("tfs_writeFile(fileC, 300 bytes = 2 blocks)", tfs_writeFile(c, big, 300));

    char ch = 0;
    check("tfs_seek(fileB, 260)", tfs_seek(b, 260));
    tfs_readByte(b, &ch);
    printf("  byte at offset 260 of fileB = '%c' (expected '%c')\n", ch, 'a' + 260 % 26);
    tfs_seek(b, 600);
    check("tfs_readByte at offset 600 (past end -> EEOF)", tfs_readByte(b, &ch));

    section("4. readdir / rename");
    tfs_readdir();
    check("tfs_rename(fileA, \"renamedA\")", tfs_rename(a, "renamedA"));
    tfs_readdir();

    section("5. delete + fragmentation + defrag");
    printf("  before delete:\n");
    tfs_displayFragments();
    check("tfs_deleteFile(fileB)", tfs_deleteFile(b));
    printf("  after deleting fileB (holes in the middle):\n");
    tfs_displayFragments();
    check("tfs_defrag()", tfs_defrag());
    printf("  after defrag (all free blocks contiguous at the end):\n");
    tfs_displayFragments();
    tfs_seek(c, 0);
    dumpFile("fileC after defrag", c, 40);

    section("6. persistence across unmount / mount");
    check("tfs_unmount()", tfs_unmount());
    check("tfs_mount(DEFAULT_DISK_NAME)", tfs_mount(DEFAULT_DISK_NAME));
    fileDescriptor c2 = tfs_openFile("fileC");
    check("tfs_openFile(\"fileC\") (existing file)", c2);
    dumpFile("fileC after remount", c2, 40);
    check("tfs_closeFile(fileC)", tfs_closeFile(c2));

    section("7. EXTRA CREDIT: hierarchical directories");
    check("tfs_createDir(\"/docs\")", tfs_createDir("/docs"));
    check("tfs_createDir(\"/docs/notes\")", tfs_createDir("/docs/notes"));
    fileDescriptor n1 = tfs_openFile("/docs/notes/todo");
    check("tfs_openFile(\"/docs/notes/todo\")", n1);
    tfs_writeFile(n1, "finish PA5", 10);
    dumpFile("/docs/notes/todo", n1, 40);
    tfs_readdir();
    check("tfs_removeDir(\"/docs\") (not empty -> ENOT_EMPTY)", tfs_removeDir("/docs"));
    check("tfs_createDir(\"/empty\")", tfs_createDir("/empty"));
    check("tfs_removeDir(\"/empty\")", tfs_removeDir("/empty"));
    check("tfs_removeAll(\"/docs\")", tfs_removeAll("/docs"));
    tfs_readdir();

    check("tfs_unmount()", tfs_unmount());
    printf("\nDemo complete.\n");
    return 0;
}
