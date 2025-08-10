/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: util.h
*
* Description:: Utility functions for path manipulation and
* formatting.
*
**************************************************************/

#ifndef _UTIL_H
#define _UTIL_H

#include "macros.h"
#include "mydirent.h"
#include "types.h"

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h> // expect POSIX types
#include <time.h>

#define MAX_TYPE(val)                                                          \
	_Generic((val),                                                            \
		BYTE: MAX_BYTE,                                                        \
		WORD: MAX_WORD,                                                        \
		DWORD: MAX_DWORD,                                                      \
		default: 0)

#define INVALID_TYPE(val)                                                      \
	_Generic((val),                                                            \
		BYTE: INVALID_BYTE,                                                    \
		WORD: INVALID_WORD,                                                    \
		DWORD: INVALID_DWORD,                                                  \
		default: 0)

#define DOWNCAST(val, type)                                                    \
	((sizeof(val) > sizeof(type) && (val) > (type)(MAX_TYPE((type)0)))         \
		 ? (INVALID_TYPE((type)0))                                             \
		 : (type)(val))

static inline BYTE sectors_per_cluster(uint64_t blknum, uint64_t blksize) {
	int num = 1; // minimum one-to-one cluster to block

	if (blknum > MAX_CLUSTERS) {
		num = blknum / MAX_CLUSTERS;

		// scale up in powers of two
		int scale = 1;
		while (scale < num) {
			scale *= 2;
		}

		num = scale;
	}

	// don't exceed 32K
	int max = MAX_CLUSTER_SIZE / blksize;
	if (num > max) {
		num = max;
	}

	assert(num >= 0 && num <= 0xff); // assert BYTE
	return (BYTE)num;
}

/**
 * Packs a tm struct time into bits for FAT time.
 */
static inline WORD time_to_fat_time(struct tm *tm_time) {
	/*
	 * Hour: 5 bits
	 * Minutes: 6 bits
	 * Seconds: 5 bits
	 */
	WORD fat_time = 0;
	fat_time |= tm_time->tm_hour << 11;
	fat_time |= tm_time->tm_min << 5;
	fat_time |= tm_time->tm_sec / 2;
	return fat_time;
}

// xxx
static inline time_t fat_time_to_time(WORD time, WORD date) {
	struct tm tm_time = {0};

	tm_time.tm_hour = (time >> 11) & 0x1f;
	tm_time.tm_min = (time >> 5) & 0x3f;
	tm_time.tm_sec = (time & 0x1f) * 2;

	tm_time.tm_year = ((date >> 9) & 0x7f) + 80;
	tm_time.tm_mon = ((date >> 5) & 0x0f) - 1;
	tm_time.tm_mday = date & 0x1f;

	return mktime(&tm_time);
}

/**
 * Packs a tm struct date into bits for FAT date.
 */
static inline WORD date_to_fat_date(struct tm *tm_time) {
	/*
	 * Year: 7 bits
	 * Month: 4 bits
	 * Day: 5 bits
	 *
	 * Microsoft(R) uses 1980, NOT 1970 like UNIX epoch time and NOT 1900 like
	 * tm_year.
	 */
	WORD fat_date = 0;
	fat_date |= (tm_time->tm_year + 1900 - 1980) << 9;
	fat_date |= (tm_time->tm_mon + 1) << 5;
	fat_date |= tm_time->tm_mday;
	return fat_date;
}

// xxx
static inline time_t fat_date_to_date(WORD date) {
	(void)date;
	return -1;
}

/**
 * Converts a tm struct seconds to ms.
 */
static inline unsigned char time_to_ms(struct tm *tm_time) {
	return tm_time->tm_sec * 1000 / 10;
}

static inline int valid_dirent(DIRENT dirent) {
	return dirent.filename[0] != (BYTE)DIR_TERMINATE;
}

static inline int unused_dirent(DIRENT dirent) {
	return dirent.filename[0] == (BYTE)DIR_UNUSED;
}

static inline DWORD dirsize(DIRENT *dir) {
	if (dir == NULL) {
		return 0;
	}

	// directory will always have at least dot and dot, so we know this
	// directory has no size
	if (!valid_dirent(dir[DOT])) {
		return 0;
	}

	DWORD size = 0;
	int idx = 0;
	while (1) {
		if (dir[idx++].filename[0] == (BYTE)DIR_TERMINATE) {
			size += sizeof(DIRENT);
			break;
		}
		size += sizeof(DIRENT);
	}

	return size;
}

static inline int find_unused(DIRENT *dir) {
	if (dir == NULL) {
		return 0;
	}

	// directory will always have at least dot and dot, so we know this
	// directory has no size
	if (!valid_dirent(dir[DOT])) {
		return 0;
	}

	int idx = 0;
	while (1) {
		if (dir[idx].filename[0] == (BYTE)DIR_TERMINATE) {
			break;
		}
		if (dir[idx].filename[0] == (BYTE)DIR_UNUSED) {
			return idx;
		}
		idx++;
	}

	return MFS_NOT_FOUND;
}

static inline int find_term(DIRENT *dir) {
	if (dir == NULL) {
		return 0;
	}

	// directory will always have at least dot and dot, so we know this
	// directory has no size
	if (!valid_dirent(dir[DOT])) {
		return 0;
	}

	int idx = 0;
	while (1) {
		if (dir[idx++].filename[0] == (BYTE)DIR_TERMINATE) {
			return --idx;
		}
	}

	return MFS_NOT_FOUND;
}

#endif // _UTIL_H
