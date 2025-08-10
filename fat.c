/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: fat.c
*
* Description:: File Allocation Table implementation with
* read/write operations.
*
**************************************************************/

#include "fat.h"
#include "freespace.h"
#include "macros.h"
#include "types.h"

#include <stdlib.h>

// global FAT pointer
FAT *fat = NULL;

int init_fat(void) {
	// FAT is in WORDs, so divide by two to get in BYTEs.
	uint64_t fat_size_bytes = vcb->sectors_per_fat * vcb->bytes_per_sector;
	uint64_t num_entries = fat_size_bytes / sizeof(WORD);

	fat = malloc(num_entries * sizeof(WORD));
	if (fat == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}
	DPRINT("fat pointer: %p", (void *)fat);

	// Read an already initialized FAT from disk.
	if (vcb->init == OLD_FS) {
		// xxx read fat
		DPRINT("Old FAT entered");
		int copies = vcb->fatnum;
		DPRINT("init_fat: FAT copies configured = %d", copies);
		uint64_t lba_pos = (uint64_t)FAT_START(vcb);
		uint64_t lba_count = (uint64_t)vcb->sectors_per_fat;

		// xxx handle error-checking our multiple copies against eachother.
		if (LBAread(fat, lba_count, lba_pos) != lba_count) {
			ERR(MFS_FAILURE, "LBA read failure.");
		}

		return MFS_SUCCESS;
	}

	DPRINT("New FAT entered");
	// Set all FAT clusters to FREE_CLUSTER.
	// WARNING: memset(2) sets BYTEs, but we need WORDs, so we use our own loop.
	for (uint64_t i = 0; i < num_entries; i++) {
		fat[i] = (WORD)FREE_CLUSTER;
	}

	// check that we indeed have FREE_CLUSTER as our FAT values.
	DPRINT("memset: Entered");
	DPRINT("fat[0]: %d", fat[0]);
	DPRINT("FREE_CLUSTER: %d", (WORD)FREE_CLUSTER);
	if (fat[0] != (WORD)FREE_CLUSTER) {
		ERR(MFS_FAILURE, "memset failed");
	}
	DPRINT("memset: Exited");

	// VCB is at RESERVED_START (logical block 0).
	fat[RESERVED_START(vcb)] = END_OF_FILE;

	// get the amount of FAT copies to write
	int copies = vcb->fatnum;
	DPRINT("copies: %d", copies);

	/** @note The last FAT key points to END_OF_FILE, but still holds data. This
	 * means the FAT doesn't terminate until AFTER the key has been read. */

	// for each copy, assign key as next until `sectors - 1`. `sectors - 1`
	// because we're zero-indexed and the last FAT key's value is END_OF_FILE.
	for (int i = 0; i < copies; i++) { // each copy loop
		// extract the sectors for the FAT from the VCB
		int sectors = vcb->sectors_per_fat;
		DPRINT("sectors: %d", sectors);

		// we add reserved so we index after reserved (resolves to one in the
		// simple case that reserved is only the VCB), and we multiply what copy
		// we're on by sectors to find the start of the copy.
		int start = RESERVED_SIZE(vcb) + (i * sectors);
		DPRINT("start: %d", start);

		for (int j = 0; j < sectors - 1; j++) { // each fat loop
			DPRINT("FAT cluster key: %d", start + j);
			DPRINT("FAT cluster value: %d", start + j + 1);
			fat[start + j] = start + j + 1; // assign key as next
		}

		// our last key points to END_OF_FILE
		fat[start + sectors - 1] = END_OF_FILE;
		DPRINT("FAT cluster key: %d", start + sectors - 1);
		DPRINT("FAT cluster value: %d", (int)END_OF_FILE);
		DPRINT("FAT cluster end of file: %d", start + sectors - 1);
	}

	// reserve FAT entries for rootfs. rootfs is always allocated; it's done in
	// init_fat so that freespace can take after this without any exceptions to
	// its ownership
	// first, setup needed variables and debug if DEBUG:
	WORD rootsize = ROOT_SIZE(vcb);
	DPRINT("rootsize inside initfat: %d", rootsize);
	DPRINT("ROOT_START: %d", ROOT_START(vcb));
	WORD start = ROOT_START(vcb);
	DPRINT("ROOT_START inside init fat: %d", start);

	// next, assign key as next for rootfs (`rootsize - 1` because we zero-index
	// and the last FAT key's value is END_OF_FILE):
	for (int i = 0; i < rootsize - 1; i++) {
		DPRINT("FAT cluster key: %d", start + i);
		DPRINT("FAT cluster value: %d", start + i + 1);
		fat[start + i] = start + i + 1;
	}

	// finally, assign last key to point to END_OF_FILE
	fat[start + rootsize - 1] = END_OF_FILE;
	DPRINT("FAT cluster key: %d", start + rootsize - 1);
	DPRINT("FAT cluster value: %d", END_OF_FILE);
	DPRINT("FAT cluster end of file: %d", start + rootsize - 1);

	// everything in the FAT is correctly initialized and we can return success.
	// freespace will take over ownership of the FAT from here.
	return MFS_SUCCESS;
}

int destroy_fat(void) {
	if (fat != NULL) {
		free(fat);
		fat = NULL;
	}
	return MFS_SUCCESS;
}

int write_fat(void) {
	if (fat == NULL) {
		ERR(MFS_FAILURE, "FAT is NULL");
	}

	// xxx dynamically calculate with a macro (see init_fat)
	WORD fat_start = 1;
	DPRINT("fat_start: %d", fat_start);
	WORD copies = vcb->fatnum;
	DPRINT("copies: %d", copies);

	WORD copies_idx = 0;
	for (int i = 0; i < copies; i++) {
		WORD start = fat_start + copies_idx;
		int ret;
		// xxx we use write_data. do we want to move our fat to our clusters
		// API? That's what write_data expects.
		if ((ret = write_data(start, fat, INVALID_WORD)), ret < 0) {
			ERR(ret, "write_data failed");
		}

		WORD ret_word = DOWNCAST(ret, WORD);
		if (ret_word == INVALID_WORD) {
			ERR(MFS_FAILURE, "DOWNCAST failed");
		}

		if (ret != vcb->sectors_per_fat) {
			ERR(MFS_FAILURE, "Data written does not match expected size");
		}

		// calculate next copy's start
		copies_idx += ret_word;
		DPRINT("copies_idx: %d", copies_idx);
	}

	return MFS_SUCCESS;
}

int read_fat(void) {
	// SEE: write_fat for implementation and xxx

	return MFS_SUCCESS;
}
