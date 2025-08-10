/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: fat.h
*
* Description:: Interface for File Allocation Table operations.
*
**************************************************************/

#ifndef _FAT_H
#define _FAT_H

#include "macros.h"
#include "types.h"
#include "vcb.h"

/**
 * Initialize the File Allocation Table (FAT) for this filesystem.
 *
 * This function serves as the initialization entry point for the FAT structure,
 * which manages the allocation of clusters across the filesystem. It handles
 * both cases of loading an existing FAT from disk (OLD_FS) or creating a new
 * FAT (NEW_FS) based on the VCB initialization state.
 *
 * For a new filesystem, it performs the following operations:
 * - Allocates memory for the global FAT table based on the VCB configuration
 * - Initializes all FAT entries to FREE_CLUSTER
 * - Reserves special clusters including the VCB
 * - Sets up the FAT copies as specified by vcb->fatnum
 * - Reserves clusters for the root filesystem (rootfs)
 * - Establishes the FAT chain structure for each copy and the root directory
 *
 * For an existing filesystem, it reads the FAT table from disk and validates
 * it.
 *
 * @pre The VCB must be initialized (vcb != NULL) with valid parameter values
 * @pre The global FAT pointer must be NULL before calling this function
 *
 * @post The global FAT pointer (fat) will point to the initialized FAT table
 * @post For a new filesystem, the FAT will be prepared with reserved entries
 * for the VCB, FAT copies, and rootfs
 * @post For an existing filesystem, the FAT will reflect the state previously
 *       stored on disk
 * @post The caller is responsible for calling write_fat() to persist a new FAT
 * to disk
 *
 * @return MFS_SUCCESS (0) on successful initialization, MFS_FAILURE (-1) if
 *         memory allocation fails or other errors occur
 */
int init_fat(void);

/**
 * Frees resources associated with the File Allocation Table.
 *
 * This function checks if the global FAT pointer is initialized and, if so,
 * deallocates its memory and sets the pointer to NULL.
 * It's typically called during system shutdown as part of the cleanup process
 * to ensure all filesystem resources are properly released.
 *
 * This function ensures proper resource management when
 * the filesystem is unmounted or the system exits.
 *
 * @pre The global FAT may be initialized (non-NULL) or already freed (NULL).
 * @post If FAT was previously allocated, its memory is freed and the global
 * pointer is set to NULL. If FAT was already NULL, the function does nothing.
 *
 * @return int MFS_SUCCESS in all cases, indicating the operation completed
 * successfully.
 */
int destroy_fat(void);

/**
 * Writes the File Allocation Table to disk.
 *
 * This function writes all copies of the FAT to their respective
 * locations on disk. Multiple copies of the FAT may be maintained
 * (as specified by vcb->fatnum), and this function ensures all
 * copies are synchronized and written to their proper locations.
 *
 * The function iterates through each FAT copy, writing the complete FAT data
 * starting at the appropriate sector as determined by the VCB configuration.
 * It uses the write_data function to perform the actual disk write operations.
 *
 * @pre The global FAT pointer must be initialized and contain valid FAT data.
 * @pre The VCB must be properly initialized with fatnum, sectors_per_fat, and
 *      other required fields.
 *
 * @post All copies of the FAT are written to their appropriate disk locations,
 *       ensuring filesystem integrity in case one copy becomes corrupted.
 *
 * @return int MFS_SUCCESS on successful write of all FAT copies, or
 *             MFS_FAILURE with appropriate error message if errors occur during
 *             the write operation.
 */
int write_fat(void);

// XXX DEPRECATED - We use freespace API.
int read_fat(void);

/* Global FAT pointer */
extern FAT *fat;

#endif // _FAT_H
