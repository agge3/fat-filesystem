#!/usr/bin/env bash

if [[ "$1" == "--help" || "$1" == "-h" ]]; then
	cat <<-EOF
	Usage: $0 [-o --out] [-c --clean [VERSION]]

	Tyler and Kat's Clean and/or Run Script.

	Options:
		-o, --out		Cat program output to 'out'
	    -c, --clean     Remove old filesystem and rebuild
	    -h, --help      Show this help message
	
	If VERSION is provided, the old filesystem and output
	will be saved with that tag.
	
	Example:
	    $0 -o -c THIS_ONE_WORKED
	EOF

	exit 0
else
	if [[ "$#" -gt 4 ]]; then	
		echo "Usage: $0 [-o --out] [-c --clean [VERSION]]"
		echo "For help, use -h or --help."
		exit 1
	fi
	
	# optionally cleanup old instance (if there is one)
	if [[ "$1" == "--clean" || "$1" == "-c" || "$2" == "--clean" || "$2" == "-c" ]]; then
		echo "Cleaning old build files..."
		make clean
	
		if [[ -n "$3" ]]; then
			echo "Filesystem saved as $3"
			mkdir -p myfs_bak out_bak
			mv myfs "myfs_bak/myfs.bak$3"
			mv out "out_bak/out$3"
			mv SampleVolume "myfs_bak/SampleVolume.bak$3"
		else
			echo "Filesystem removed"
			rm myfs
			rm SampleVolume
		fi
	fi
	
	echo "Creating container..."
	docker build -t fs .
	
	if [[ "$1" == "-o" || "$1" == "--out" ]]; then
		# cat to out
		echo "Starting container..."
		docker run -it --rm \
			-v "$(pwd):/home/fs/app"	\
			fs \
			> out 2>&1
	else
		echo "Starting container (else)..."
		docker run -it --rm \
			-v "$(pwd):/home/fs/app"	\
			fs
	fi
fi

exit 0
