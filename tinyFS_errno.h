// TinyFS unified error codes. All errors are negative; 0 means success.
// These are informational only (for reporting), not for control flow.
#ifndef TINYFS_ERRNO_H
#define TINYFS_ERRNO_H

#define TFS_SUCCESS         0
#define EDISK_OPEN         -1   /* could not open / create the disk file      */
#define EDISK_IO           -2   /* read/write/seek on the disk file failed    */
#define EDISK_BADBLOCK     -3   /* block number outside the disk              */
#define EDISK_BADDISK      -4   /* disk number not open / invalid             */
#define EDISK_SIZE         -5   /* nBytes too small / disk file wrong size    */
#define ENOT_MOUNTED       -6   /* no file system is mounted                  */
#define EALREADY_MOUNTED   -7   /* a file system is already mounted           */
#define EBAD_FS            -8   /* disk is not a valid TinyFS image           */
#define EBAD_NAME          -9   /* name empty, >10 chars or not alphanumeric  */
#define ENO_SPACE          -10  /* no free blocks left                        */
#define EBAD_FD            -11  /* file descriptor not open / out of range    */
#define EEOF               -12  /* file pointer is past the end of file       */
#define EBAD_OFFSET        -13  /* seek offset outside the file               */
#define ENOT_FOUND         -14  /* file or directory does not exist           */
#define EEXISTS            -15  /* name already exists in that directory      */
#define ENOT_EMPTY         -16  /* directory is not empty                     */
#define EIS_DIR            -17  /* operation expects a file, got a directory  */
#define ENOT_DIR           -18  /* path component is not a directory          */
#define ETOO_MANY_OPEN     -19  /* resource table is full                     */
#define EBAD_ARG           -20  /* NULL pointer / invalid argument            */

#endif
