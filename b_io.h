/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: b_io.h
*
* Description:: Implementation of buffered input/output operations
* for the file system. This module provides an interface similar to
* standard I/O functions (open, read, write, close)
* It handles file creation, reading, writing, and
* resource management through a file control block array
* system that coordinates with the lower-level filesystem
* components.
*
**************************************************************/

#ifndef _B_IO_H
#define _B_IO_H

#include "mfs.h"

#define INVALID_FD (-1)

typedef int b_io_fd;

/**
 * @struct b_inode
 * Our simplified, less robust version on an inode for an open file handle. We
 * store the parent's start_cluster and our file handle's index into the parent
 * in this structure. This is so modifications can occur to the directory
 * between open calls, and we don't hold stale references if that occurs. Our
 * directories can thus be resized under our nose without invalidating our
 * pointers (since we hold a static reference to disk state). The limitation of
 * this design, however, is if a directory is deleted, or trimmed of DIR_UNSED,
 * then our static reference is invalidated. Our solution to that problem would
 * be to maintain a simple update table of our inodes, so we can refer to that
 * to find if our state has been invalidated (and redirect to the lookup table).
 * For now though, we assume that start_cluster and index are never invalidated;
 * if they are, then our file handle is invalidated and should no longer be
 * used. Operations such as fs_rmdir and dir_trim (anything that touches
 * start_cluster or index) are the cases that invalidate this file handle.
 *
 * @remark The alternative to this is to never hold a reference at all, and
 * simply write the directory to disk after every call of b_io. This solution
 * also avoids an invalidated reference in the above stated limitations.
 * However, we opt against that solution to avoid repetitive disk syncs between
 * I/O operations. The solution we'd opt for instead to address these
 * limitations is to maintain a lookup table of inodes that's updated on
 * invalidating operations.
 *
 * @var WORD start_cluster The start cluster of the parent directory this file
 * handle belongs to.
 * @var int index The index into the parent of this file handle.
 */
typedef struct b_inode {
	/**
	 * The start cluster of the parent directory this file
	 * handle belongs to.
	 */
	WORD start_cluster;

	/**
	 * The index into the parent of this file handle.
	 */
	int index;
} b_inode;

typedef struct b_fcb {
	WORD loc;
	WORD cluster;
	char *buf;	// holds the open file buffer
	int index;	// holds the current position in the buffer
	int buflen; // holds how many valid bytes are in the buffer
	int flags;
	DIRENT fh;
	b_inode inode;
} b_fcb;

/**
 * Initializes the buffered I/O subsystem for file operations.
 *
 * This function prepares the file control block array (fcbArray) for use,
 * setting up the necessary data structures before any file operations can be
 * performed. It is automatically called by other b_io functions if the
 * subsystem hasn't been initialized, but can also be called explicitly at
 * program startup for cleaner initialization.
 *
 * @pre None. This function can be called at any time and will safely handle
 * multiple initialization attempts with no side effects.
 *
 * @post If successful, the global fcbArray is initialized with empty file
 * control blocks, each marked as free and available for use. The global startup
 * flag is set to ON, indicating that the buffer I/O subsystem is ready for file
 * operations.
 * @post If the system was already initialized (startup == ON), the function
 * performs no operations and simply returns success.
 *
 * @return int    MFS_SUCCESS (0) on successful initialization or if already
 * initialized, MFS_FAILURE (-1) if an error occurs during initialization (such
 * as if the startup flag cannot be set properly).
 */
int b_init(void);

/**
 * Opens a file for buffered I/O operations.
 *
 * This function establishes access to a file in the filesystem for reading,
 * writing, or both based on the provided flags. It allocates necessary
 * resources to manage buffered operations and returns a file descriptor for
 * subsequent operations.
 *
 * @pre The system automatically initializes if needed. The pathname must be a
 * valid non-NULL string, and flags must contain valid access mode
 * specifications.
 *
 * @post Upon success, memory is allocated for a file buffer of CLUSTER_SIZE,
 * and the first data cluster is loaded if the file exists and contains data.
 * @post The file's location, current position, and state information are stored
 *       in the file control block array for efficient access.
 * @post For newly created files, directory entries are established, but disk
 * space allocation occurs only when data is written.
 *
 * @param char *filename    Path to the target file, either absolute or relative
 * to the current working directory.
 * @param int flags         Standard POSIX access mode flags:
 *                          - O_RDONLY: Read-only access
 *                          - O_WRONLY: Write-only access
 *                          - O_RDWR: Read and write access
 *                          - O_CREAT: Create file if it doesn't exist
 *                          - O_TRUNC: Reset file size to zero if it exists
 *                          - O_APPEND: Position at end of file before writing
 *
 * @return b_io_fd          Non-negative file descriptor on success for use with
 *                          subsequent operations, or INVALID_FD (-1) on
 * failure.
 */
b_io_fd b_open(char *filename, int flags);

/**
 * Reads data from an open file into a provided buffer.
 *
 * This function transfers data from an open file into a caller-supplied buffer,
 * handling all the necessary buffer management and disk operations. It reads up
 * to the requested number of bytes, but may return fewer if the end of file is
 * reached.
 *
 * @pre The file system must be initialized (automatic initialization occurs if
 * needed).
 * @pre The file descriptor must be valid (between 0 and MAXFCBS-1) and
 * represent an open file with read permissions (O_RDONLY or O_RDWR).
 * @pre The buffer must be non-NULL and large enough to hold at least 'count'
 * bytes.
 *
 * @post The function updates the file's current position after successful
 * reads.
 * @post If the internal buffer is exhausted, additional data is loaded from
 * disk as needed to satisfy the read request when possible.
 *
 * @param b_io_fd fd       File descriptor obtained from a previous call to
 * b_open.
 * @param char *buffer     Destination buffer where read data will be placed.
 * @param int count        Maximum number of bytes to read.
 *
 * @return int             The actual number of bytes read, which may be less
 * than requested if end of file is reached. Returns 0 when the file position is
 * already at end of file. Returns MFS_FAILURE
 *                         (-1) if an error occurs.
 *
 * @note The read operation is broken into three parts for efficiency:
 *       1. Data supplied from the current buffer
 *       2. Data read directly from disk in whole cluster units
 *       3. Any remaining data loaded into a fresh buffer
 * @note Reading beyond the end of file returns only the available bytes.
 */
int b_read(b_io_fd fd, char *buffer, int count);

/**
 * Writes data from a provided buffer to an open file.
 *
 * This function transfers data from a caller-supplied buffer to an open file,
 * managing buffer operations and disk writes efficiently. It handles growing
 * files as needed and ensures data consistency.
 *
 * @pre The file system must be initialized (automatic initialization occurs if
 * needed).
 * @pre The file descriptor must be valid (between 0 and MAXFCBS-1) and
 * represent an open file with write permissions (O_WRONLY or O_RDWR).
 * @pre The buffer must be non-NULL and contain at least 'count' bytes of data.
 *
 * @post The function updates the file's current position after successful
 * writes.
 * @post If necessary, the file is grown on disk to accommodate the new data.
 * @post Internal buffer contents are flushed to disk when full or when required
 *       for file extension.
 *
 * @param b_io_fd fd       File descriptor obtained from a previous call to
 * b_open.
 * @param char *buffer     Source buffer containing the data to be written.
 * @param int count        Number of bytes to write.
 *
 * @return int             The actual number of bytes written, which will match
 * the requested count if successful. Returns MFS_FAILURE (-1) if an error
 * occurs.
 *
 * @note The write operation is divided into three parts for efficiency:
 *       1. Data written to the current in-memory buffer
 *       2. Data written directly to disk in whole cluster units
 *       3. Any remaining data placed in a fresh buffer
 * @note The file size is automatically extended as needed to accommodate
 * writes.
 */
int b_write(b_io_fd fd, char *buffer, int count);

int b_seek(b_io_fd fd, off_t offset, int whence);

/**
 * Closes an open file and releases associated resources.
 *
 * This function finalizes all pending operations on an open file, writes any
 * buffered data to disk, updates directory entries with current file metadata,
 * and releases all allocated resources associated with the file descriptor.
 *
 * @pre The file system must be initialized.
 * @pre The file descriptor must be valid (between 0 and MAXFCBS-1) and
 * represent an open file.
 *
 * @post The file's current metadata (size, timestamps, etc.) is written to its
 *       parent directory on disk, preserving changes made during the session.
 * @post Any buffered data not yet written to disk is flushed to ensure data
 * integrity.
 * @post All memory allocated for the file's buffer is freed.
 * @post The file control block is marked as available for reuse by future
 * b_open calls.
 *
 * @param b_io_fd fd       File descriptor obtained from a previous call to
 * b_open.
 *
 * @return int             MFS_SUCCESS (0) if the file was successfully closed,
 *                         MFS_FAILURE (-1) if an error occurred.
 */
int b_close(b_io_fd fd);

/**
 * Terminates the buffered I/O subsystem and releases resources.
 *
 * This function performs final cleanup of the buffer I/O system, ensuring all
 * resources are properly released before program termination. It verifies that
 * the system was properly initialized before attempting cleanup.
 *
 * @pre The file system should be initialized (startup == ON) before calling
 * this function. If the system is not initialized, the function will return
 * with a failure status.
 * @pre All open files should be closed with b_close() before calling b_exit to
 *      ensure proper data persistence and resource cleanup.
 *
 * @post The buffer I/O subsystem is marked as inactive (startup == OFF).
 * @post All global state related to buffer I/O is reset to a clean state.
 * @post After this function completes successfully, any further calls to buffer
 *       I/O functions will require reinitialization via b_init().
 *
 * @return int             MFS_SUCCESS (0) if the buffer I/O system was
 * successfully shut down, or MFS_FAILURE (-1) if an error occurred (typically
 * because the system was not initialized).
 */
int b_exit(void);

#endif
