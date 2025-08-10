#!/usr/bin/env bash

# optionally cleanup old instance (if there is one)
if [[ "$1" == "--clean" || "$1" == "-c" ]]; then
	echo "Cleaning old build files..."
	make clean
	rm myfs
	rm SampleVolume
	#rm -rf "$(pwd)/syslog"
fi

echo "Creating container..."
docker build -t fs .
mkdir -p "$(pwd)/syslog"

echo "Starting container..."
docker run -it --rm \
	-v "$(pwd):/home/fs/app"	\
	-v "$(pwd)/syslog:/var/log" \
	fs
