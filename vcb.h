/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: vcb.h
*
* Description:: Volume Control Block structure definition and
* interface.
*
**************************************************************/

#ifndef _VCB_H
#define _VCB_H

#include "macros.h"
#include "types.h"
#include "util.h"

#include "external/fsLow.h"

/**
 * @struct VCB
 * Volume control block.
 */
typedef struct VCB {
	/* BIOS Parameter Block: */
	BYTE init;

	/**
	 * OEM identifier
	 */
	BYTE oem[OEM_SIZE];

	/**
	 * Number of bytes per sector.
	 */
	WORD bytes_per_sector;

	/**
	 * Number of sectors per cluster.
	 */
	BYTE sectors_per_cluster;

	/**
	 * Number of reserved sectors.
	 */
	WORD reserved_sectors;

	/**
	 * Number of File Allocation Tables (FAT's).
	 */
	BYTE fatnum;

	/**
	 * Number of root directory entries.
	 */
	WORD rootdirs;

	/**
	 * Number of sectors per FAT.
	 */
	WORD sectors_per_fat;

	/**
	 * Number of sectors per track.
	 * @warning Deprecated from FAT specification to use as total_clusters. We
	 * don't need to be aware of disk geometry.
	 */
	// WORD		sectors_per_track;

	/**
	 * Total clusters.
	 *
	 * @note The maximum number is 65,535 - exactly the maximum number of FAT16
	 * clusters. We will always operate in this specification due to the
	 * assignment specification.
	 */
	WORD total_clusters;

	/**
	 * Number of hidden sectors.
	 */
	DWORD hidden;

	/* Extended Boot Record: */

	/**
	 * Unique identifier: for verifying filesystem format.
	 *
	 * @note 64 bits vs. the FAT specification's BYTE of either 0x28 or 0x29.
	 */
	uint64_t signature;

	/**
	 * Volume ID.
	 */
	DWORD id;

	/**
	 * Volume string label. Padded with zeroes.
	 */
	BYTE label[LABEL_SIZE];

	/**
	 * System identifier string. Padded with space characters.
	 */
	BYTE sysid[SYSID_SIZE];
} __attribute__((packed)) VCB;

/* Function declarations */

/**
 * Wrapper for startPartitionSystem for our domain-specific initialization.
 */
int start_part(const char *name, uint64_t *volsize, uint64_t *blksize);

int close_part(void);

/**
 * Handles the initialization of the filesystem Volume Control Block (VCB). It
 * can either create a new VCB or intialize a previously instantiated one. This
 * is to be called upon intialization of the filesystem.
 *
 * @param uint64_t blknum		The number of blocks on the filesystem.
 *
 * @param uint64_t blksize		The size of a block on the filesystem.
 *
 * @return MFS_SUCCESS upon success or MFS_FAILURE on failure.
 */
int init_vcb(uint64_t blknum, uint64_t blksize);

/**
 * Handles writing the information of the VCB at exitFileSystem(). Not to be
 * called anywhere else.
 *
 * @return MFS_SUCCESS upon success or MFS_FAILURE on failure.
 */
int write_vcb(void);

/**
 * Cleanup for VCB structure. Once we have written it to disk, we need to
 * subsequently free its memory. Should only be called at exitFileSystem()
 * after write_vcb finishes.
 *
 * @return MFS_SUCCESS upon success or MFS_FAILURE on failure.
 */
int destroy_vcb(void);

/**
 * Helper function to calculate the amount of sectors per FAT, based on how
 * large this filesystem is.
 *
 * @param WORD total_clusters		The total amount of clusters in the
 * 									filesystem.
 *
 * @param uint64_t blksize			The size of a block in bytes.
 *
 * @return The amount of sectors per FAT, in WORD.
 */
WORD sectors_per_fat(WORD total_clusters, uint64_t blksize);

/**
 * Global VCB pointer.
 */
extern VCB *vcb;

#endif // _VCB_H
