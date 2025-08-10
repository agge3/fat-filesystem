/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: vcb.c
*
* Description:: Volume Control Block implementation
* with functions to initialize.
*
**************************************************************/

#include "vcb.h"
#include "types.h"
#include <stdlib.h>
#include <string.h>

#include <inttypes.h>
// for portability

// global VCB pointer
VCB *vcb = NULL;

int start_part(const char *name, uint64_t *volsize, uint64_t *blksize) {
	int ret = startPartitionSystem((char *)name, volsize, blksize);
	switch (ret) {
	case 0:
		// xxx open file?
		break;
	case -1:
		// file exists, but cannot open for write
		// xxx ?
		break;
	case -2:
		// insufficient space for volume
		ERR(MFS_FAILURE, "Insufficient space for volume.\n");
	default:
		break;
	}

	if (*volsize > MAX_CLUSTERS * MAX_CLUSTER_SIZE) {
		// we can extend - isn't max 1G the spec?
		ERR(MFS_FAILURE, "Volume size cannot exceed 2G.\n");
	}

	return MFS_SUCCESS;
}

int close_part(void) { return closePartitionSystem(); }

WORD sectors_per_fat(WORD total_clusters, uint64_t blksize) {
	// We need total_clusters of entries in the FAT. Each cluster entry is WORD
	// size, meaning two BYTEs for each cluster.
	uint64_t bytes = (uint64_t)total_clusters * 2;

	// blocks = (bytes + block_size - 1) / block_size
	uint64_t blocks = (bytes + blksize - 1) / blksize;

	// xxx handle overflow gracefully
	// xxx we could actually just convert our words to 64 bit words in the
	// typedef - as they're supposed to be (e.g., amd64 is 64 bit words).
	assert(/*blocks >= 0 && */ blocks <= 0xffff); // assert WORD
	DPRINT("%" PRIu64 " blocks", blocks);
	return (WORD)blocks;
}

int init_vcb(uint64_t blknum, uint64_t blksize) {
	// Pseudocode:
	// 	look at block 0.
	// 	is there anything there?
	// 	if not, initialize ourselves there and create a random signature.
	// 	if so, does the signature match our signature?
	// 	if not, exit with err.
	// 	else, continue.

	// zero-out a fresh initialization - no garbage from memory.
	vcb = calloc(blksize, sizeof(BYTE));
	if (vcb == NULL) {
		ERR(MFS_FAILURE, "Failed to allocate memory for VCB.\n");
	}

	// Read the first block of the low-level filesystem into our VCB struct - it
	// should be the VCB. If it's not, then we have a bad filesystem.
	// xxx handle if our lbaPosition is not at block 0 in the LBA.
	int pos = 0;
	int lba_ret;
	if ((lba_ret = LBAread(vcb, 1, pos)), lba_ret != 1) {
		free(vcb);
		vcb = NULL;
		ERR(MFS_FAILURE, "Disk read error.\n");
	}

	if (vcb->signature == PART_SIGNATURE || vcb->signature == PART_SIGNATURE2) {
		return MFS_SUCCESS;
	}

	// New filesystem:
	vcb->init = NEW_FS;

	char oem[5] = {'M', 'Y', 'F', 'S', '1'};
	int oidx = 0;
	while (oidx < 5) {
		vcb->oem[oidx] = oem[oidx];
		oidx++;
	}
	// no need to pad - zeroed-out

	vcb->bytes_per_sector = blksize;

	vcb->sectors_per_cluster = sectors_per_cluster(blknum, blksize);

	// One for the VCB.
	vcb->reserved_sectors = 1;

	// The FAT and the backup FAT.
	vcb->fatnum = 2;

	// Set maximum number of directories in root.
	// 8 directory entries fit in a 512 byte block, so a multiple of 8 to keep
	// the interface clean.
	vcb->rootdirs = ROOTDIRS;

	// XXX Will always (not)-round correctly with 512 byte blocks.
	vcb->total_clusters = blknum / vcb->sectors_per_cluster;
	DPRINT("total_clusters: %d", vcb->total_clusters);

	vcb->sectors_per_fat = sectors_per_fat(vcb->total_clusters, blksize);
	DPRINT("sectors_per_fat: %d", vcb->sectors_per_fat);

	// If partitioned, number of sectors before this partition.
	vcb->hidden = 0;

	vcb->signature = PART_SIGNATURE;

	// Assign volume label bytes.
	// xxx handle multiple volumes
	char label[5] = {'M', 'Y', 'F', 'S', '0'};
	int lidx = 0;
	while (lidx < 5) {
		vcb->label[lidx] = label[lidx];
		lidx++;
	}
	// no need to pad - zeroed-out

	// Assign system ID bytes.
	char sysid[2] = {'N', 'A'};
	int sidx = 0;
	while (sidx < 2) {
		vcb->sysid[sidx] = sysid[sidx];
		sidx++;
	}
	// no need to pad - zeroed-out

	return MFS_SUCCESS;
}

int write_vcb(void) {
	int pos = 0;
	int lba_ret;
	if ((lba_ret = LBAwrite(vcb, 1, pos)), lba_ret != 1) {
		free(vcb);
		vcb = NULL;
		ERR(MFS_FAILURE, "Disk write error.\n");
	}

	return MFS_SUCCESS;
}

int destroy_vcb(void) {
	if (vcb == NULL) { // already destroyed
		WARN(MFS_FAILURE, "Attempt to destroy NULL VCB.\n");
	}

	free(vcb);
	vcb = NULL;

	return MFS_SUCCESS;
}
