/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: types.h
*
* Description:: Type definitions and constants for File System.
*
**************************************************************/

#ifndef _TYPES_H
#define _TYPES_H

#include <stdint.h>

// Comment/uncomment for testing mode.
//#define TEST
// #define FINAL

// Comment/uncomment for debug mode.
//#define DEBUG

// Return codes:
#define MFS_SUCCESS 0
#define MFS_FAILURE -1
#define MFS_NOT_FOUND -2
#define MFS_NOT_DIR -3

// Maximum path buffer size.
#define PATH_SIZE 256
// Maximum buffer size for strings.
#define BUFFER_SIZE 256

// VCB constants:
#define LABEL_SIZE 10
#define SYSID_SIZE 8
#define OEM_SIZE 8
#define ROOTDIRS 32

#define NEW_FS 1
#define OLD_FS 0

// FAT attributes:
// XXX we rarely use, but we do use DIR_ATTR heavily
#define RO_ATTR 0x0
#define HIDDEN_ATTR 0x1
#define SYS_ATTR 0x2
#define VOLNAME_ATTR 0x3
#define DIR_ATTR 0x4
#define ARCHIVE_ATTR 0x5

// FAT allocators:
#define MAX_CLUSTERS 65535
#define MAX_DIRENTS 512
#define VOLUME_START 0

// We define max cluster size to not be over 32K.
#define MAX_CLUSTER_SIZE 32768

// FAT constants:
#define FREE_CLUSTER 0xfff5

#define RESERVED_CLUSTER 0xfff6
#define BAD_SECTOR 0xfff7
#define END_OF_FILE 0xfff8
#define DIR_UNUSED 0xe5
#define DIR_TERMINATE 0x0
#define FILENAME_SIZE 219
#define DIRENT_SIZE 256

// XXX We rarely use, but we could find some use for confirming our disk size is
// something that FAT can handle.
#define CLUSTER_START 0x0003
#define CLUSTER_END 0xffef

/**
 * Our API is largely inspired by Microsoft(R)'s FAT16. We support the same
 * amount of maximum disk space (4G), and thus define our words to support the
 * disk space. Recall: On amd64_x86, a word is 64 bits (8 bytes). We use 8
 * unsigned bits as a byte, our word is 16 bits (2 bytes) and our double-words
 * are 32 bits (4 bytes). This is now antiquated word length on a modern
 * amd64_x86 architecture, but addresses nicely our maximum size support for our
 * goals (10M). We typedef these, because we can easily expand our filesystem to
 * support 64 bit words at later point by easily changing these typedefs. If we
 * stay consistent to our API (we have), then we can use our API's word length
 * and update as neccessary in the future to support a larger filesystem.
 */
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;

/**
 * Since we use unsigned for our bytes, we also define sentinel values
 * (INVALID), that we use for bad bytes.
 */
#define INVALID_BYTE 0xff
#define INVALID_WORD 0xffff
#define INVALID_DWORD 0xffffffff

/**
 * We also define a MAX for our bytes, so we have them available and can make
 * sure we're not at MAX (and likely to overflow). MAX is the same definition as
 * INVALID, but is used for clarity when the byte in question is supposed to be
 * MAX, but not INVALID.
 */
#define MAX_BYTE 0xff
#define MAX_WORD 0xffff
#define MAX_DWORD 0xffffffff

/**
 * We use a POSIX-inspired filesystem structure (dot and dot dot directory
 * entries for self and parent). We define those indices here - 0 for dot and 1
 * for dot dot - so we're declarative what we're indexing.
 */
#define DOT 0
#define DOT_DOT 1

/**
 * Our new directories have a dot, dot dot, and DIR_TERMINATE entry (to
 * terminate the directory "vector"). We define the expected size of a new
 * directory according to that initialization state.
 */
#define CREATEDIR_SIZE 2

#define ROOT_INDEX -2

/**
 * The File Allocation Table (FAT).
 */
typedef WORD FAT;

/**
 * The root filesystem.
 */
typedef BYTE ROOTFS;

/*
 * B_io state flags.
 */
#define ON 1
#define OFF 0
// XXX MAKE THESE DIFFERENT
#define EMPTY_BLOCKNUM -1
#define EMPTY_OFFSET -1
#define PI_UNINITIALIZED ((PathInfo *)-2)

#define MAXFCBS 20 // The maximum number of files open at one time

#endif // _TYPES_H
