/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: fsInit.c
*
* Description:: Main driver for file system assignment.
*
* This file is where you will start and initialize your system
*
**************************************************************/

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#include "api.h"
#include "fat.h"
#include "macros.h"
#include "rootfs.h"
#include "types.h"
#include "vcb.h"

#include "external/fsLow.h"
#include "mfs.h"

int initFileSystem(uint64_t numberOfBlocks, uint64_t blockSize) {
	printf(
		"Initializing File System with %ld blocks with a block size of %ld\n",
		numberOfBlocks, blockSize);

	// xxx how the globals should be initialized
	init_vcb(numberOfBlocks, blockSize);
	assert(vcb != NULL);

	init_fat();
	// DDUMP(fat, vcb->sectors_per_fat * vcb->bytes_per_sector, "fat");
	assert(fat != NULL);

	init_rootfs();
	assert(rootfs != NULL);

	return 0;
}

void exitFileSystem() {
	printf("System exiting\n");

	// Write what we have in memory.
	// xxx error checking
	write_vcb();

	// DDUMP(fat, vcb->sectors_per_fat * vcb->bytes_per_sector, "fat");
	write_rootfs();

	write_fat();

	// Destroy any objects we have in memory.
	destroy_rootfs();
	assert(rootfs == NULL); // xxx fails

	destroy_fat();
	assert(fat == NULL);

	destroy_vcb();
	assert(vcb == NULL);
}
